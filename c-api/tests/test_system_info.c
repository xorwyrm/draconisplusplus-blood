#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../include/draconis_c.h"

static int failures = 0;

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);            \
      failures++;                                                                \
    }                                                                            \
  } while (0)

#define EXPECT_INVALID(expr)                                                     \
  do {                                                                           \
    DracErrorCode code = (expr);                                                 \
    if (code != DRAC_ERROR_INVALID_ARGUMENT) {                                   \
      fprintf(stderr, "FAIL %s:%d: %s returned %d\n", __FILE__, __LINE__, #expr, \
              (int)code);                                                        \
      failures++;                                                                \
    }                                                                            \
  } while (0)

static void check_error_code(DracErrorCode code) {
  CHECK((int)code >= 0 && (int)code <= 17);
}

static void check_text(DracCacheManager* mgr, DracErrorCode (*get)(DracCacheManager*, char**)) {
  char* value = (char*)0x1;
  DracErrorCode rc = get(mgr, &value);
  if (rc == DRAC_SUCCESS) {
    CHECK(value != NULL && value[0] != '\0');
    DracFreeString(value);
  } else {
    check_error_code(rc);
    CHECK(value == NULL);
  }
}

int main(void) {
  DracCacheManager* mgr = DracCreateCacheManager();
  CHECK(mgr != NULL);
  if (!mgr)
    return 1;

  // Null arguments are rejected with INVALID_ARGUMENT, as in the C++ API.
  DracResourceUsage usage;
  DracCPUCores cores;
  DracOSInfo os_info;
  char* text = NULL;
  DracDiskInfoList disks;
  DracDiskInfo disk;
  DracDisplayInfoList displays;
  DracDisplayInfo display;
  DracNetworkInterfaceList ifaces;
  DracNetworkInterface iface;
  DracBattery battery;

  EXPECT_INVALID(DracGetMemInfo(NULL, &usage));
  EXPECT_INVALID(DracGetMemInfo(mgr, NULL));
  EXPECT_INVALID(DracGetCpuCores(NULL, &cores));
  EXPECT_INVALID(DracGetCpuCores(mgr, NULL));
  EXPECT_INVALID(DracGetOperatingSystem(NULL, &os_info));
  EXPECT_INVALID(DracGetOperatingSystem(mgr, NULL));
  EXPECT_INVALID(DracGetDesktopEnvironment(NULL, &text));
  EXPECT_INVALID(DracGetDesktopEnvironment(mgr, NULL));
  EXPECT_INVALID(DracGetWindowManager(NULL, &text));
  EXPECT_INVALID(DracGetWindowManager(mgr, NULL));
  EXPECT_INVALID(DracGetShell(NULL, &text));
  EXPECT_INVALID(DracGetShell(mgr, NULL));
  EXPECT_INVALID(DracGetHost(NULL, &text));
  EXPECT_INVALID(DracGetHost(mgr, NULL));
  EXPECT_INVALID(DracGetCPUModel(NULL, &text));
  EXPECT_INVALID(DracGetCPUModel(mgr, NULL));
  EXPECT_INVALID(DracGetGPUModel(NULL, &text));
  EXPECT_INVALID(DracGetGPUModel(mgr, NULL));
  EXPECT_INVALID(DracGetKernelVersion(NULL, &text));
  EXPECT_INVALID(DracGetKernelVersion(mgr, NULL));
  EXPECT_INVALID(DracGetDiskUsage(NULL, &usage));
  EXPECT_INVALID(DracGetDiskUsage(mgr, NULL));
  EXPECT_INVALID(DracGetDisks(NULL, &disks));
  EXPECT_INVALID(DracGetDisks(mgr, NULL));
  EXPECT_INVALID(DracGetSystemDisk(NULL, &disk));
  EXPECT_INVALID(DracGetSystemDisk(mgr, NULL));
  EXPECT_INVALID(DracGetOutputs(NULL, &displays));
  EXPECT_INVALID(DracGetOutputs(mgr, NULL));
  EXPECT_INVALID(DracGetPrimaryOutput(NULL, &display));
  EXPECT_INVALID(DracGetPrimaryOutput(mgr, NULL));
  EXPECT_INVALID(DracGetNetworkInterfaces(NULL, &ifaces));
  EXPECT_INVALID(DracGetNetworkInterfaces(mgr, NULL));
  EXPECT_INVALID(DracGetPrimaryNetworkInterface(NULL, &iface));
  EXPECT_INVALID(DracGetPrimaryNetworkInterface(mgr, NULL));
  EXPECT_INVALID(DracGetBatteryInfo(NULL, &battery));
  EXPECT_INVALID(DracGetBatteryInfo(mgr, NULL));

  // Every free function accepts NULL and clears its fields.
  DracFreeString(NULL);
  DracFreeOSInfo(NULL);
  DracFreeDiskInfo(NULL);
  DracFreeDiskInfoList(NULL);
  DracFreeDisplayInfoList(NULL);
  DracFreeNetworkInterface(NULL);
  DracFreeNetworkInterfaceList(NULL);
  DracFreePluginInfoList(NULL);
  DracFreePluginFieldList(NULL);
  DracUnloadPlugin(NULL);
  DracDestroyCacheManager(NULL);

  uint64_t uptime = DracGetUptime();
  CHECK(uptime > 0);

  memset(&usage, 0xAA, sizeof(usage));
  CHECK(DracGetMemInfo(mgr, &usage) == DRAC_SUCCESS);
  CHECK(usage.totalBytes > 0);
  CHECK(usage.usedBytes <= usage.totalBytes);

  memset(&cores, 0xAA, sizeof(cores));
  CHECK(DracGetCpuCores(mgr, &cores) == DRAC_SUCCESS);
  CHECK(cores.logical >= cores.physical);
  CHECK(cores.physical > 0);
  CHECK(cores.logical > 0);

  memset(&os_info, 0xAA, sizeof(os_info));
  CHECK(DracGetOperatingSystem(mgr, &os_info) == DRAC_SUCCESS);
  CHECK(os_info.name != NULL && os_info.name[0] != '\0');
  CHECK(os_info.version != NULL);
  CHECK(os_info.id != NULL && os_info.id[0] != '\0');
  DracFreeOSInfo(&os_info);
  CHECK(os_info.name == NULL && os_info.version == NULL && os_info.id == NULL);
  DracFreeOSInfo(&os_info);

  check_text(mgr, DracGetDesktopEnvironment);
  check_text(mgr, DracGetWindowManager);
  check_text(mgr, DracGetShell);
  check_text(mgr, DracGetHost);
  check_text(mgr, DracGetCPUModel);
  check_text(mgr, DracGetGPUModel);
  check_text(mgr, DracGetKernelVersion);

  memset(&usage, 0xAA, sizeof(usage));
  CHECK(DracGetDiskUsage(mgr, &usage) == DRAC_SUCCESS);
  CHECK(usage.totalBytes > 0);
  CHECK(usage.usedBytes <= usage.totalBytes);

  memset(&disks, 0xAA, sizeof(disks));
  CHECK(DracGetDisks(mgr, &disks) == DRAC_SUCCESS);
  CHECK(disks.count > 0);
  CHECK(disks.items != NULL);
  for (size_t i = 0; i < disks.count; ++i) {
    DracDiskInfo* item = &disks.items[i];
    CHECK(item->name != NULL && item->name[0] != '\0');
    CHECK(item->mountPoint != NULL && item->mountPoint[0] != '\0');
    CHECK(item->filesystem != NULL);
    CHECK(item->driveType != NULL);
    CHECK(item->usedBytes <= item->totalBytes);
  }
  DracFreeDiskInfoList(&disks);
  CHECK(disks.items == NULL && disks.count == 0);
  DracFreeDiskInfoList(&disks);

  memset(&disk, 0xAA, sizeof(disk));
  CHECK(DracGetSystemDisk(mgr, &disk) == DRAC_SUCCESS);
  CHECK(disk.name != NULL && disk.mountPoint != NULL);
  CHECK(disk.filesystem != NULL && disk.driveType != NULL);
  CHECK(disk.isSystemDrive);
  DracFreeDiskInfo(&disk);
  CHECK(disk.name == NULL && disk.mountPoint == NULL);
  CHECK(disk.filesystem == NULL && disk.driveType == NULL);
  DracFreeDiskInfo(&disk);

  memset(&displays, 0xAA, sizeof(displays));
  DracErrorCode outputs_rc = DracGetOutputs(mgr, &displays);
  if (outputs_rc == DRAC_SUCCESS) {
    CHECK(displays.count > 0);
    CHECK(displays.items != NULL);
    DracFreeDisplayInfoList(&displays);
    CHECK(displays.items == NULL && displays.count == 0);
  } else {
    check_error_code(outputs_rc);
    CHECK(displays.items == NULL && displays.count == 0);
  }
  DracFreeDisplayInfoList(&displays);

  DracErrorCode primary_rc = DracGetPrimaryOutput(mgr, &display);
  if (primary_rc != DRAC_SUCCESS)
    check_error_code(primary_rc);

  memset(&ifaces, 0xAA, sizeof(ifaces));
  CHECK(DracGetNetworkInterfaces(mgr, &ifaces) == DRAC_SUCCESS);
  CHECK(ifaces.count > 0);
  CHECK(ifaces.items != NULL);
  for (size_t i = 0; i < ifaces.count; ++i) {
    DracNetworkInterface* item = &ifaces.items[i];
    CHECK(item->name != NULL && item->name[0] != '\0');
  }
  DracFreeNetworkInterfaceList(&ifaces);
  CHECK(ifaces.items == NULL && ifaces.count == 0);
  DracFreeNetworkInterfaceList(&ifaces);

  memset(&iface, 0xAA, sizeof(iface));
  DracErrorCode primary_iface_rc = DracGetPrimaryNetworkInterface(mgr, &iface);
  if (primary_iface_rc == DRAC_SUCCESS) {
    CHECK(iface.name != NULL && iface.name[0] != '\0');
    DracFreeNetworkInterface(&iface);
    CHECK(iface.name == NULL && iface.ipv4Address == NULL);
    CHECK(iface.ipv6Address == NULL && iface.macAddress == NULL);
  } else {
    check_error_code(primary_iface_rc);
    CHECK(iface.name == NULL);
  }
  DracFreeNetworkInterface(&iface);

  DracErrorCode battery_rc = DracGetBatteryInfo(mgr, &battery);
  if (battery_rc == DRAC_SUCCESS) {
    CHECK((int)battery.status >= DRAC_BATTERY_UNKNOWN &&
          (int)battery.status <= DRAC_BATTERY_NOT_PRESENT);
    CHECK(battery.percentage <= 100 || battery.percentage == UINT8_MAX);
    CHECK(battery.timeRemainingSecs >= -1);
  } else {
    check_error_code(battery_rc);
  }

  DracDestroyCacheManager(mgr);

  if (failures != 0) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  printf("system info C API: ok\n");
  return 0;
}
