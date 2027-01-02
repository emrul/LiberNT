/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A display the graphics kernel names in a monitor event maps its screen again
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include "subsystems/win/win32k/win32kbase/displayout.c"
#include <hostrt.h>
#include <string.h>
#include "session.h"

#define DEVICES 2

static const PCW32K_SESSION_PART HostBaseParts[] = { &W32kDisplayLayoutSessionPart };

static W32K_PDEV Devices[DEVICES];
static DEVMODEW Current[DEVICES];
static ULONG DriverWidth[DEVICES], ModeSets[DEVICES];
static ULONG Finished, Refreshed;
static BOOLEAN FailMode;
static LONG TopologyDepth;

HSEMAPHORE APIENTRY EngCreateSemaphore(VOID) { return (HSEMAPHORE)&TopologyDepth; }
VOID APIENTRY EngAcquireSemaphore(HSEMAPHORE Semaphore) { HOST_CHECK(Semaphore == (HSEMAPHORE)&TopologyDepth && TopologyDepth++ == 0); }
VOID APIENTRY EngReleaseSemaphore(HSEMAPHORE Semaphore) { HOST_CHECK(Semaphore == (HSEMAPHORE)&TopologyDepth && TopologyDepth-- == 1); }
BOOL APIENTRY EngIsSemaphoreOwnedByCurrentThread(HSEMAPHORE Semaphore) { (VOID)Semaphore; return TopologyDepth != 0; }
BOOLEAN NTAPI W32kIsUserLocked(VOID) { return FALSE; }
BOOLEAN NTAPI W32kSessionOwnsConsole(VOID) { return TRUE; }
VOID NTAPI W32kRefreshComposition(VOID) { Refreshed++; }
PLONG W32kMapAdapterCounter(VOID) { return NULL; }
VOID W32kWatchDisplayDevices(PW32K_DISPLAY_SIGNALS Signals) { (VOID)Signals; }
VOID W32kCountDisplayChange(VOID) { }

BOOLEAN W32kIsDisplayDevicePresent(ULONG Number) { return Number < DEVICES; }
BOOLEAN W32kQueryOtherDisplayDevice(const ULONG *Known, ULONG Count, ULONG Index, PULONG Number)
{
    (VOID)Known; (VOID)Count; (VOID)Index;
    *Number = 0;
    return FALSE;
}
PW32K_PDEV W32kOpenDetachedPdev(ULONG Number) { (VOID)Number; return NULL; }
VOID W32kCloseDetachedPdev(PW32K_PDEV Pdev) { (VOID)Pdev; }
BOOLEAN W32kSourceHasMonitor(PW32K_PDEV Pdev) { (VOID)Pdev; return TRUE; }
BOOLEAN W32kStoredDisplayMode(PW32K_PDEV Pdev, PDEVMODEW Mode) { (VOID)Pdev; (VOID)Mode; return FALSE; }
BOOLEAN W32kStoredDisplayAttach(ULONG Number, PBOOLEAN Attached) { (VOID)Number; *Attached = FALSE; return FALSE; }

BOOLEAN W32kQueryDriverMode(PW32K_PDEV Pdev, PDEVMODEW Mode)
{
    if (DriverWidth[Pdev->DeviceNumber] == 0)
        return FALSE;
    Mode->dmPelsWidth = DriverWidth[Pdev->DeviceNumber];
    return TRUE;
}

ULONG W32kQueryDisplayPdevs(PW32K_PDEV *Pdevs, ULONG Count)
{
    ULONG Index;

    HOST_CHECK(Count >= DEVICES);
    for (Index = 0; Index < DEVICES; Index++)
        Pdevs[Index] = &Devices[Index];
    return DEVICES;
}

BOOLEAN W32kSnapshotDisplay(PCUNICODE_STRING Name, ULONG Index, PW32K_DISPLAY_SNAPSHOT Snapshot)
{
    HOST_CHECK(Name->Length == 0);
    if (Index >= DEVICES)
        return FALSE;
    memset(Snapshot, 0, sizeof(*Snapshot));
    Snapshot->Pdev = &Devices[Index];
    return TRUE;
}
VOID W32kCloseDisplaySnapshot(PW32K_DISPLAY_SNAPSHOT Snapshot) { (VOID)Snapshot; }
VOID W32kInitDisplayMode(PW32K_PDEV Pdev, PDEVMODEW Mode) { (VOID)Pdev; (VOID)Mode; }
VOID W32kCurrentDisplaySettings(PW32K_DISPLAY_SNAPSHOT Snapshot, PDEVMODEW Mode) { *Mode = Current[Snapshot->Pdev->DeviceNumber]; }
VOID W32kPdevSize(PW32K_PDEV Pdev, PLONG Width, PLONG Height)
{
    *Width = (LONG)Current[Pdev->DeviceNumber].dmPelsWidth;
    *Height = (LONG)Current[Pdev->DeviceNumber].dmPelsHeight;
}

NTSTATUS W32kJoinPdev(ULONG Number, const DEVMODEW *Mode, PW32K_PDEV *Pdev)
{
    (VOID)Mode; (VOID)Pdev;
    HOST_CHECK_MSG(FALSE, "display %lu joins", (unsigned long)Number);
    return STATUS_UNSUCCESSFUL;
}
VOID W32kLeavePdev(PW32K_PDEV Pdev) { HOST_CHECK_MSG(FALSE, "display %lu leaves", (unsigned long)Pdev->DeviceNumber); }

LONG W32kEngChangePdevMode(PW32K_PDEV Pdev, const DEVMODEW *Mode)
{
    HOST_CHECK(TopologyDepth == 1);
    ModeSets[Pdev->DeviceNumber]++;
    if (FailMode)
        return DISP_CHANGE_FAILED;
    Current[Pdev->DeviceNumber] = *Mode;
    return DISP_CHANGE_SUCCESSFUL;
}

NTSTATUS W32kReplaceMonitors(PW32K_PDEV *Pdevs, const RECTL *Rects, ULONG Count, PW32K_OLD_MONITORS *Old)
{
    (VOID)Rects;
    HOST_CHECK(Count == DEVICES && Pdevs[0] == &Devices[0] && Pdevs[1] == &Devices[1]);
    *Old = NULL;
    return STATUS_SUCCESS;
}

VOID W32kFinishLayoutChange(PW32K_LAYOUT_CHANGE Change)
{
    HOST_CHECK(TopologyDepth == 0 && Change->ModesSet);
    Finished++;
}

static VOID Start(VOID)
{
    ULONG Index;

    for (Index = 0; Index < DEVICES; Index++)
    {
        Devices[Index].DeviceNumber = Index;
        memset(&Current[Index], 0, sizeof(Current[Index]));
        Current[Index].dmSize = sizeof(Current[Index]);
        Current[Index].dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_POSITION;
        Current[Index].dmPelsWidth = 1024;
        Current[Index].dmPelsHeight = 768;
        Current[Index].dmBitsPerPel = 32;
        Current[Index].dmPosition.x = (LONG)Index * 1024;
        DriverWidth[Index] = 1024;
        ModeSets[Index] = 0;
    }
    Finished = Refreshed = 0;
    FailMode = FALSE;
}

static VOID Event(ULONG_PTR Cookie)
{
    VIDEO_WIN32K_CALLBACKS_PARAMS Params = { VideoDxgkMonitorEventCallout, (PVOID)Cookie, 0, STATUS_PENDING };

    W32kDisplayCallout(&Params);
    HOST_CHECK(Params.Status == STATUS_SUCCESS);
    W32kProcessDisplayChanges();
    HOST_CHECK(TopologyDepth == 0 && W32kDisplaySignals->Changed == 0);
}

static VOID Check(const char *Case, ULONG First, ULONG Second, ULONG Told)
{
    HOST_CHECK_MSG(ModeSets[0] == First && ModeSets[1] == Second && Finished == Told,
                   "%s: the displays are set %lu and %lu times, the windows told %lu times", Case,
                   (unsigned long)ModeSets[0], (unsigned long)ModeSets[1], (unsigned long)Finished);
}

int main(void)
{
    HostSessionState.UserState = HOST_SESSION_AREA(HostBaseParts);
    HOST_CHECK(NT_SUCCESS(W32kInitializeDisplayLayout()));

    Start();
    Event(1);
    Check("the first display is named in its own mode", 1, 0, 1);
    HOST_CHECK(Current[0].dmPelsWidth == 1024 && Current[0].dmPelsHeight == 768);
    W32kSignalDisplayScan(W32kDisplaySignals);
    W32kProcessDisplayChanges();
    Check("a scan after the event", 1, 0, 1);
    Event(1);
    Check("a second event", 2, 0, 2);

    Start();
    Event(2);
    Check("the second display is named", 0, 1, 1);

    Start();
    Event(0);
    Check("an event without a device", 0, 0, 0);

    Start();
    DriverWidth[1] = 1280;
    Event(2);
    Check("the driver is in another mode", 0, 1, 1);
    HOST_CHECK(Current[1].dmPelsWidth == 1280);

    Start();
    DriverWidth[0] = 0;
    Event(1);
    Check("the driver has no mode", 0, 0, 0);
    HOST_CHECK(Refreshed == 1);

    Start();
    FailMode = TRUE;
    Event(1);
    Check("the mode is refused", 1, 0, 0);
    FailMode = FALSE;
    Event(1);
    Check("the next event", 2, 0, 1);
    return HOST_CHECK_DONE();
}
