// Machenike L8 Max (369B:0044 / 369B:0043) and related ITON 369B mice, on the NearLink
// receiver or a USB cable.
//
// Read-only protocol from the official L8 Driver's Iton_HIDMOU_Com_x86.dll:
// report_device_status (0x50). Hardware-tested on an L8 Max, firmware 1.0.55.
//
//   Output, 64 bytes: A0 50 00 ...
//   Input,  64 bytes: A1 50 <mode> ... <battery/flags> ... <firmware>
//
// reply[2] selects the transport: 1 = NearLink receiver, 2 = USB cable; zero is asleep/unlinked.
// reply[8] bit 7 is the charging flag and, outside wired charging, bits 0..6 are the battery
// percentage. Wired charging replies (A1 50 02 ... BC ...) carry a fixed 60 in the low bits even
// when the mouse was just at 20-something percent; switching to NearLink then exposed the real
// level. Do not present that field as a live percentage. See docs/machenike_l8max.md.

#include "drivers.h"

namespace {

constexpr USHORT kVendor = 0x369B;
constexpr USHORT kUsagePage = 0xFFA0;
constexpr USHORT kUsage = 0x0002;
constexpr size_t kReportLength = 64;
constexpr int kTimeoutMs = 500;

// PID table used by the official L8 driver. The L8 Max switches between 0043 and 0044;
// the other entries share this status protocol but are untested here. Keeping the
// exact table avoids probing unrelated 369B devices such as the ML903 NearLink mice.
bool IsL8FamilyPid(USHORT pid) {
    switch (pid) {
    case 0x00A3: case 0x00B4: case 0x0013: case 0x0014:
    case 0x0053: case 0x0054: case 0x0043: case 0x0044:
    case 0x0133: case 0x0154: case 0x0123: case 0x0144:
        return true;
    default:
        return false;
    }
}

bool IsStatusCollection(const HidColl& c) {
    return c.page() == kUsagePage && c.usage() == kUsage &&
           c.inLen() == kReportLength && c.outLen() == kReportLength;
}

struct Reading {
    BYTE percent = 0;
    bool charging = false;
    bool wired = false;
};

bool QueryBattery(const HidColl& collection, Reading& reading) {
    HidDev d;
    if (!d.Open(collection)) return false;
    d.Flush();

    std::vector<BYTE> request(kReportLength, 0);
    request[0] = 0xA0;
    request[1] = 0x50;

    std::vector<BYTE> reply;
    bool written = false;
    int n = d.WriteAndRead(request, reply, kTimeoutMs, &written);
    if (!written || n != static_cast<int>(kReportLength) || reply.size() != kReportLength) return false;
    if (reply[0] != 0xA1 || reply[1] != 0x50) return false;
    if (reply[2] != 1 && reply[2] != 2) return false;  // sleeping, unlinked, or an unknown transport
    const BYTE percent = reply[8] & 0x7F;
    if (percent > 100) return false;

    reading.percent = percent;
    reading.charging = (reply[8] & 0x80) != 0;
    reading.wired = reply[2] == 2;
    return true;
}

std::wstring StableBaseKey(USHORT pid) {
    // The L8 Max may enumerate as either PID; keep history and settings attached across that change.
    if (pid == 0x0043 || pid == 0x0044) return L"machenike:l8max";
    return L"machenike:l8max:" + std::to_wstring(pid);
}

std::wstring DisplayName(const HidColl& collection, USHORT pid) {
    std::wstring name = HidProduct(collection);
    if (name.empty()) return (pid == 0x0043 || pid == 0x0044) ? L"Machenike L8 Max" : L"Machenike L8";
    if (name.rfind(L"Machenike", 0) == 0 || name.rfind(L"机械师", 0) == 0) return name;
    return L"Machenike " + name;
}

}  // namespace

void PollMachenikeL8Max(PollContext& ctx) {
    for (auto [vid, pid] : ctx.Products(kVendor)) {
        if (!IsL8FamilyPid(pid)) continue;

        for (const HidColl* c : ctx.Find(vid, pid, [](const HidColl& item) { return IsStatusCollection(item); })) {
            // Reserve the known product even when it is asleep or the transport fails, so a
            // generic fallback never reports the receiver as an unsupported device.
            ctx.Claim(vid, pid);

            Reading reading;
            if (!QueryBattery(*c, reading)) break;  // one bounded query per product

            DeviceStatus s;
            s.key = ctx.StableKey(StableBaseKey(pid));
            s.name = DisplayName(*c, pid);
            s.kind = DeviceKind::Mouse;
            s.via = reading.wired ? L"USB cable" : L"NearLink receiver";
            // The low seven bits are a fixed 60 field in wired charging captures, not a usable
            // battery reading. Leave the percentage unknown so the UI keeps only the last valid
            // level and history records nothing until the mouse returns a trustworthy reply.
            s.percent = (reading.wired && reading.charging) ? -1 : reading.percent;
            s.charging = reading.charging;
            ctx.Add(s, vid, pid);
            break;  // one exact status collection per product
        }
    }
}
