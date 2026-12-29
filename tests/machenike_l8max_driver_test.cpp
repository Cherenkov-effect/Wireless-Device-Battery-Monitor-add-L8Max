// Production poller with a simulated HID transport. Fixtures include an L8 Max capture.
#include "../src/drivers/drivers.h"

#include <cstdio>

void PollMachenikeL8Max(PollContext& ctx);

namespace {

int failures = 0;
int opens = 0;
int flushes = 0;
int requests = 0;
int productReads = 0;
bool openOk = true;
bool requestOk = true;
bool hasReply = true;
int reportedLength = -1;
std::wstring product = L"L8 Max";
std::vector<BYTE> reply;
const char* current = "";

void Check(bool result, const char* expression, int line) {
    if (!result) {
        std::printf("FAIL %s:%d %s\n", current, line, expression);
        ++failures;
    }
}
#define CHECK(x) Check((x), #x, __LINE__)

std::vector<BYTE> ValidReply(BYTE percent = 32) {
    std::vector<BYTE> r(64, 0);
    r[0] = 0xA1;
    r[1] = 0x50;
    r[2] = 0x01;
    r[3] = 0x03;
    r[8] = percent;
    r[15] = 0x01;
    r[16] = 0x00;
    r[17] = 0x37;
    return r;
}

HidColl Collection(USHORT pid = 0x0044) {
    HidColl c;
    c.vid = 0x369B;
    c.pid = pid;
    c.path = L"receiver";
    c.caps.UsagePage = 0xFFA0;
    c.caps.Usage = 0x0002;
    c.caps.InputReportByteLength = 64;
    c.caps.OutputReportByteLength = 64;
    return c;
}

PollContext Context(USHORT pid = 0x0044) {
    opens = flushes = requests = productReads = 0;
    openOk = requestOk = hasReply = true;
    reportedLength = -1;
    product = L"L8 Max";
    reply = ValidReply();

    PollContext ctx;
    ctx.colls = { Collection(pid) };
    return ctx;
}

std::wstring Connected(USHORT pid, const std::vector<BYTE>& response, int percent,
                       const wchar_t* via = L"NearLink receiver", bool charging = false) {
    auto ctx = Context(pid);
    reply = response;
    PollMachenikeL8Max(ctx);
    CHECK(ctx.out.size() == 1);
    CHECK(ctx.IsClaimed(0x369B, pid));
    CHECK(opens == 1 && flushes == 1 && requests == 1);
    if (ctx.out.size() == 1) {
        const auto& s = ctx.out[0];
        CHECK(s.name == L"Machenike L8 Max");
        CHECK(s.kind == DeviceKind::Mouse);
        CHECK(s.via == via);
        CHECK(s.percent == percent && s.connected && !s.asleep);
        CHECK(s.charging == charging);
        return s.key;
    }
    return L"";
}

}  // namespace

bool HidDev::Open(const HidColl& c) {
    c_ = c;
    ++opens;
    return openOk;
}
void HidDev::Close() {}
void HidDev::Flush() { ++flushes; }
int HidDev::WriteAndRead(const std::vector<BYTE>& data, std::vector<BYTE>& out, int timeoutMs,
                         bool* writeSucceeded) {
    ++requests;
    std::vector<BYTE> expected(64, 0);
    expected[0] = 0xA0;
    expected[1] = 0x50;
    CHECK(data == expected);
    CHECK(timeoutMs > 0 && timeoutMs <= 1000);
    if (writeSucceeded) *writeSucceeded = requestOk;
    if (!requestOk || !hasReply) return -1;
    out = reply;
    return reportedLength >= 0 ? reportedLength : static_cast<int>(out.size());
}
std::wstring HidProduct(const HidColl&) {
    ++productReads;
    return product;
}

int main() {
    current = "captured L8 Max awake 32%";
    const std::vector<BYTE> captured = {
        0xA1, 0x50, 0x01, 0x03, 0x0D, 0x02, 0x04, 0x25, 0x20, 0x44, 0x03, 0x04,
        0x02, 0x06, 0x04, 0x01, 0x00, 0x37, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    Connected(0x0044, captured, 32);
    CHECK(productReads == 1);

    current = "captured wired charging reply does not expose its fixed 60 field as a level";
    const std::vector<BYTE> wiredCapture = {
        0xA1, 0x50, 0x02, 0x03, 0x0D, 0x02, 0x04, 0x25, 0xBC, 0x44, 0x03, 0x04,
        0x02, 0x06, 0x04, 0x01, 0x00, 0x37, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    std::wstring wiredKey = Connected(0x0043, wiredCapture, -1, L"USB cable", true);
    CHECK(wiredKey == L"machenike:l8max");

    current = "wired mode without the charging flag still reports its level";
    auto wiredDischarging = ValidReply(44);
    wiredDischarging[2] = 0x02;
    Connected(0x0043, wiredDischarging, 44, L"USB cable", false);

    current = "PID 0043 is the same L8 Max identity across enumeration changes";
    std::wstring key44 = Connected(0x0044, ValidReply(44), 44);
    std::wstring key43 = Connected(0x0043, ValidReply(43), 43);
    CHECK(!key44.empty() && key44 == key43);

    current = "official L8-driver PID table accepts another family member";
    Connected(0x00A3, ValidReply(55), 55);

    current = "zero and full percentages are valid";
    Connected(0x0044, ValidReply(0), 0);
    Connected(0x0044, ValidReply(100), 100);

    current = "wired charging never exposes its low-bit value, including 0 and 100";
    auto zeroCharging = ValidReply(0);
    zeroCharging[2] = 0x02;
    zeroCharging[8] = 0x80;
    Connected(0x0043, zeroCharging, -1, L"USB cable", true);
    auto fullCharging = ValidReply(0);
    fullCharging[2] = 0x02;
    fullCharging[8] = 0xE4;
    Connected(0x0043, fullCharging, -1, L"USB cable", true);

    current = "missing product string gets a stable display name";
    auto ctx = Context();
    product = L"";
    PollMachenikeL8Max(ctx);
    CHECK(ctx.out.size() == 1 && ctx.out[0].name == L"Machenike L8 Max");

    current = "existing Machenike or Chinese brand prefix is not duplicated";
    for (const wchar_t* branded : { L"Machenike L8 Max", L"机械师 L8 Max" }) {
        ctx = Context();
        product = branded;
        PollMachenikeL8Max(ctx);
        CHECK(ctx.out.size() == 1 && ctx.out[0].name == branded);
    }

    current = "sleeping reply is claimed but not added";
    ctx = Context();
    reply.assign(64, 0);
    reply[0] = 0xA1;
    reply[1] = 0x50;
    PollMachenikeL8Max(ctx);
    CHECK(ctx.out.empty() && ctx.IsClaimed(0x369B, 0x0044) && requests == 1);

    current = "zero status is ignored even when later bytes contain a stale percentage";
    auto stale = ValidReply(47);
    stale[2] = 0x00;
    ctx = Context();
    reply = stale;
    PollMachenikeL8Max(ctx);
    CHECK(ctx.out.empty() && ctx.IsClaimed(0x369B, 0x0044) && requests == 1);

    current = "unknown transport status is ignored";
    auto unknownTransport = ValidReply(47);
    unknownTransport[2] = 0x03;
    ctx = Context();
    reply = unknownTransport;
    PollMachenikeL8Max(ctx);
    CHECK(ctx.out.empty() && ctx.IsClaimed(0x369B, 0x0044) && requests == 1);

    current = "malformed replies are ignored";
    struct BadReply { const char* label; std::vector<BYTE> data; int length; };
    std::vector<BadReply> bad;
    auto wrongReport = ValidReply(); wrongReport[0] = 0xA2; bad.push_back({ "report id", wrongReport, -1 });
    auto wrongCommand = ValidReply(); wrongCommand[1] = 0x51; bad.push_back({ "command", wrongCommand, -1 });
    auto badPercent = ValidReply(); badPercent[8] = 101; bad.push_back({ "percent", badPercent, -1 });
    auto badChargingPercent = ValidReply(); badChargingPercent[2] = 0x02; badChargingPercent[8] = 0xE5;
    bad.push_back({ "charging percent", badChargingPercent, -1 });
    auto shortReply = ValidReply(); shortReply.resize(63); bad.push_back({ "size", shortReply, -1 });
    auto shortRead = ValidReply(); bad.push_back({ "read count", shortRead, 63 });
    for (const auto& item : bad) {
        current = item.label;
        ctx = Context();
        reply = item.data;
        reportedLength = item.length;
        PollMachenikeL8Max(ctx);
        CHECK(ctx.out.empty() && ctx.IsClaimed(0x369B, 0x0044) && requests == 1);
    }

    current = "ML903 NearLink products and unknown 369B products are never probed";
    for (USHORT pid : { USHORT(0x0024), USHORT(0x0114), USHORT(0x0134), USHORT(0x9999) }) {
        ctx = Context(pid);
        PollMachenikeL8Max(ctx);
        CHECK(ctx.out.empty() && ctx.claimed.empty() && opens == 0 && requests == 0);
    }

    current = "strict vendor and collection match";
    for (int field = 0; field < 7; ++field) {
        ctx = Context();
        auto& c = ctx.colls[0];
        switch (field) {
        case 0: c.vid = 0x369A; break;
        case 1: c.caps.UsagePage = 0xFFA1; break;
        case 2: c.caps.Usage = 0x0003; break;
        case 3: c.caps.InputReportByteLength = 63; break;
        case 4: c.caps.OutputReportByteLength = 63; break;
        case 5: c.caps.InputReportByteLength = 65; break;
        case 6: c.caps.OutputReportByteLength = 65; break;
        }
        PollMachenikeL8Max(ctx);
        CHECK(ctx.out.empty() && ctx.claimed.empty() && opens == 0 && requests == 0);
    }

    current = "already claimed product is skipped";
    ctx = Context();
    ctx.Claim(0x369B, 0x0044);
    PollMachenikeL8Max(ctx);
    CHECK(opens == 0 && requests == 0);

    current = "open, write and missing-reply failures stay bounded";
    ctx = Context(); openOk = false;
    PollMachenikeL8Max(ctx);
    CHECK(ctx.out.empty() && ctx.IsClaimed(0x369B, 0x0044) && requests == 0);
    ctx = Context(); requestOk = false;
    PollMachenikeL8Max(ctx);
    CHECK(ctx.out.empty() && ctx.IsClaimed(0x369B, 0x0044) && requests == 1);
    ctx = Context(); hasReply = false;
    PollMachenikeL8Max(ctx);
    CHECK(ctx.out.empty() && ctx.IsClaimed(0x369B, 0x0044) && requests == 1);

    current = "only one collection is queried per product";
    ctx = Context();
    ctx.colls.push_back(Collection());
    PollMachenikeL8Max(ctx);
    CHECK(ctx.out.size() == 1 && opens == 1 && requests == 1);

    if (failures) {
        std::printf("Machenike L8 Max: %d failed checks\n", failures);
        return 1;
    }
    std::puts("Machenike L8 Max driver tests passed (captures, wired charging, PID switch, table, validation, conflicts, bounds).");
}
