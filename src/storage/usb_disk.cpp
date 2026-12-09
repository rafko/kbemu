#include "usb_disk.h"

#include <USBMSC.h>
#include <esp_partition.h>
#include <wear_levelling.h>

#include <algorithm>
#include <atomic>
#include <mutex>

#include "config.h"
#include "diskio_impl.h"
#include "ff.h"

namespace usbdisk {
namespace {

constexpr const char* kPartition = "ffat";
constexpr const char* kLabel = "KEYCHRON";

wl_handle_t g_wl = WL_INVALID_HANDLE;
size_t g_sector = 4096;
uint32_t g_sectors = 0;
char g_drv[3] = "0:";
FATFS* g_fs = nullptr;
bool g_mounted = false;
bool g_exposed = false;

std::mutex g_wlMx;  // dostęp do wear levelling: TinyUSB (komputer) + FatFS (urządzenie)
std::mutex g_fsMx;  // ponowne montowanie FAT vs. listowanie/otwieranie
std::atomic<bool> g_hostWrote{false};
std::atomic<int> g_openFiles{0};

USBMSC g_msc;
String g_mscVendor;
String g_mscProduct;
uint8_t* g_rmw = nullptr;  // bufor sektora dla zapisów częściowych

// --- sterownik dysku dla FatFS (urządzenie) -----------------------------------

DSTATUS diskInit(BYTE) { return 0; }
DSTATUS diskStatus(BYTE) { return 0; }

DRESULT diskRead(BYTE, BYTE* buff, uint32_t sector, UINT count) {
  std::lock_guard<std::mutex> lk(g_wlMx);
  return wl_read(g_wl, sector * g_sector, buff, count * g_sector) == ESP_OK ? RES_OK : RES_ERROR;
}

// Używane tylko przy formatowaniu – poza tym urządzenie nie zapisuje na pendrive.
DRESULT diskWrite(BYTE, const BYTE* buff, uint32_t sector, UINT count) {
  std::lock_guard<std::mutex> lk(g_wlMx);
  const size_t addr = sector * g_sector, len = count * g_sector;
  if (wl_erase_range(g_wl, addr, len) != ESP_OK) return RES_ERROR;
  return wl_write(g_wl, addr, buff, len) == ESP_OK ? RES_OK : RES_ERROR;
}

DRESULT diskIoctl(BYTE, BYTE cmd, void* buff) {
  switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *static_cast<LBA_t*>(buff) = g_sectors; return RES_OK;
    case GET_SECTOR_SIZE: *static_cast<WORD*>(buff) = static_cast<WORD>(g_sector); return RES_OK;
    case GET_BLOCK_SIZE: *static_cast<DWORD*>(buff) = 1; return RES_OK;
    default: return RES_ERROR;
  }
}

const ff_diskio_impl_t kDiskio = {diskInit, diskStatus, diskRead, diskWrite, diskIoctl};

// --- USB MSC (komputer) ---------------------------------------------------------

int32_t mscRead(uint32_t lba, uint32_t offset, void* buffer, uint32_t bufsize) {
  std::lock_guard<std::mutex> lk(g_wlMx);
  return wl_read(g_wl, lba * g_sector + offset, buffer, bufsize) == ESP_OK ? static_cast<int32_t>(bufsize) : -1;
}

int32_t mscWrite(uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t bufsize) {
  std::lock_guard<std::mutex> lk(g_wlMx);
  size_t addr = lba * g_sector + offset;
  size_t done = 0;
  while (done < bufsize) {
    const size_t secStart = addr - addr % g_sector;
    const size_t inSec = addr - secStart;
    const size_t n = std::min<size_t>(bufsize - done, g_sector - inSec);
    const uint8_t* src = buffer + done;
    if (inSec != 0 || n != g_sector) {  // zapis części sektora: odczyt-zmiana-zapis
      if (wl_read(g_wl, secStart, g_rmw, g_sector) != ESP_OK) return -1;
      memcpy(g_rmw + inSec, src, n);
      src = g_rmw;
    }
    if (wl_erase_range(g_wl, secStart, g_sector) != ESP_OK) return -1;
    if (wl_write(g_wl, secStart, src, g_sector) != ESP_OK) return -1;
    addr += n;
    done += n;
  }
  g_hostWrote = true;
  return static_cast<int32_t>(bufsize);
}

bool mscStartStop(uint8_t, bool start, bool loadEject) {
  if (loadEject && !start) {
    g_hostWrote = true;
    LOG("pendrive: wysunięty w systemie");
  }
  return true;
}

// --- FAT po stronie urządzenia --------------------------------------------------

FRESULT mountFs() {
  if (!g_fs) g_fs = static_cast<FATFS*>(calloc(1, sizeof(FATFS)));
  if (!g_fs) return FR_NOT_ENOUGH_CORE;
  return f_mount(g_fs, g_drv, 1);
}

// Komputer coś zapisał -> stan FAT w pamięci urządzenia jest nieaktualny: zamontuj od nowa.
// Tylko gdy nic nie jest otwarte (otwarte pliki wskazują na stary stan). Wołać pod g_fsMx.
void refreshIfNeeded() {
  if (!g_hostWrote || g_openFiles > 0) return;
  g_hostWrote = false;
  f_mount(nullptr, g_drv, 0);
  g_mounted = mountFs() == FR_OK;
}

bool validName(const String& n) {
  return !n.isEmpty() && n.length() < 200 && n.indexOf('/') < 0 && n.indexOf('\\') < 0 && !n.startsWith(".");
}

class FatSource : public TextSource {
 public:
  explicit FatSource(const String& name) : name_(name) { ++g_openFiles; }
  ~FatSource() override {
    if (open_) f_close(&fil_);
    --g_openFiles;
  }

  bool open(const String& path) {
    open_ = f_open(&fil_, path.c_str(), FA_READ) == FR_OK;
    size_ = open_ ? static_cast<uint32_t>(f_size(&fil_)) : 0;
    return open_;
  }

  int read() override {
    if (bufPos_ >= bufLen_) {
      UINT br = 0;
      if (!open_ || f_read(&fil_, buf_, sizeof(buf_), &br) != FR_OK || br == 0) return -1;
      bufLen_ = br;
      bufPos_ = 0;
    }
    ++pos_;
    return buf_[bufPos_++];
  }
  uint32_t position() const override { return pos_; }
  uint32_t size() const override { return size_; }
  const char* name() const override { return name_.c_str(); }
  bool rewind() override {
    bufLen_ = bufPos_ = 0;
    pos_ = 0;
    return open_ && f_lseek(&fil_, 0) == FR_OK;
  }

 private:
  FIL fil_{};
  bool open_ = false;
  String name_;
  uint32_t size_ = 0;
  uint32_t pos_ = 0;
  uint8_t buf_[512];
  size_t bufLen_ = 0;
  size_t bufPos_ = 0;
};

}  // namespace

bool begin(bool exposeMsc, const String& vendor, const String& product) {
  const esp_partition_t* part =
      esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, kPartition);
  if (!part) {
    LOG("pendrive: brak partycji %s (sprawdź partitions.csv)", kPartition);
    return false;
  }
  if (wl_mount(part, &g_wl) != ESP_OK) {
    LOG("pendrive: wl_mount nieudany");
    return false;
  }
  g_sector = wl_sector_size(g_wl);
  g_sectors = wl_size(g_wl) / g_sector;
  g_rmw = static_cast<uint8_t*>(malloc(g_sector));

  BYTE pdrv = 0xFF;
  if (!g_rmw || ff_diskio_get_drive(&pdrv) != ESP_OK) {
    LOG("pendrive: brak wolnego napędu FatFS");
    return false;
  }
  ff_diskio_register(pdrv, &kDiskio);
  g_drv[0] = static_cast<char>('0' + pdrv);

  FRESULT r = mountFs();
  if (r == FR_NO_FILESYSTEM) {  // pierwszy start – sformatuj (tylko gdy brak FAT, nie przy innych błędach)
    LOG("pendrive: formatuję FAT...");
    void* work = malloc(g_sector);
    const MKFS_PARM opt = {static_cast<BYTE>(FM_ANY | FM_SFD), 0, 0, 0, 0};
    r = work ? f_mkfs(g_drv, &opt, work, g_sector) : FR_NOT_ENOUGH_CORE;
    free(work);
    if (r == FR_OK) {
      f_mount(nullptr, g_drv, 0);
      r = mountFs();
      if (r == FR_OK) f_setlabel((String(g_drv) + kLabel).c_str());
    }
  }
  g_mounted = r == FR_OK;
  LOG("pendrive: FAT %s, %lu KB", g_mounted ? "ok" : "BŁĄD",
      static_cast<unsigned long>(static_cast<uint64_t>(g_sectors) * g_sector / 1024));

  if (exposeMsc && g_mounted) {
    // SCSI Inquiry: vendorID max 8 znaków, productID max 16 znaków.
    g_mscVendor = vendor.isEmpty() ? String(cfg::USB_MANUFACTURER) : vendor;
    if (g_mscVendor.length() > 8) g_mscVendor.remove(8);
    g_mscProduct = product.isEmpty() ? String(cfg::USB_PRODUCT) : product;
    if (g_mscProduct.length() > 16) g_mscProduct.remove(16);
    g_msc.vendorID(g_mscVendor.c_str());
    g_msc.productID(g_mscProduct.c_str());
    g_msc.productRevision("1.0");
    g_msc.onRead(mscRead);
    g_msc.onWrite(mscWrite);
    g_msc.onStartStop(mscStartStop);
    g_msc.mediaPresent(true);
    g_msc.isWritable(true);
    g_exposed = g_msc.begin(g_sectors, static_cast<uint16_t>(g_sector));
    LOG("pendrive: USB MSC %s", g_exposed ? "włączony" : "BŁĄD");
  }
  return g_mounted;
}

bool available() { return g_mounted; }
bool exposed() { return g_exposed; }
uint64_t totalBytes() { return static_cast<uint64_t>(g_sectors) * g_sector; }

uint64_t freeBytes() {
  std::lock_guard<std::mutex> lk(g_fsMx);
  refreshIfNeeded();
  if (!g_mounted) return 0;
  DWORD freeClusters = 0;
  FATFS* fs = nullptr;
  if (f_getfree(g_drv, &freeClusters, &fs) != FR_OK || !fs) return 0;
  return static_cast<uint64_t>(freeClusters) * fs->csize * g_sector;
}

std::vector<Entry> list() {
  std::vector<Entry> out;
  std::lock_guard<std::mutex> lk(g_fsMx);
  refreshIfNeeded();
  if (!g_mounted) return out;
  FF_DIR dir;
  FILINFO fno;
  const String root = String(g_drv) + "/";
  if (f_opendir(&dir, root.c_str()) != FR_OK) return out;
  while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0]) {
    if (fno.fattrib & (AM_DIR | AM_HID | AM_SYS)) continue;  // katalogi, pliki systemowe Windows
    if (fno.fname[0] == '.') continue;                       // ._plik z macOS itp.
    out.push_back({String(fno.fname), static_cast<size_t>(fno.fsize)});
  }
  f_closedir(&dir);
  std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
  return out;
}

bool exists(const String& name) {
  if (!validName(name)) return false;
  std::lock_guard<std::mutex> lk(g_fsMx);
  refreshIfNeeded();
  FILINFO fno;
  return g_mounted && f_stat((String(g_drv) + "/" + name).c_str(), &fno) == FR_OK && !(fno.fattrib & AM_DIR);
}

std::unique_ptr<TextSource> open(const String& name) {
  if (!validName(name)) return nullptr;
  std::lock_guard<std::mutex> lk(g_fsMx);
  refreshIfNeeded();
  if (!g_mounted) return nullptr;
  auto src = std::make_unique<FatSource>(name);
  if (!src->open(String(g_drv) + "/" + name)) return nullptr;
  return src;
}

}  // namespace usbdisk
