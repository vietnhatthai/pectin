#include "wifi_native_wpa2.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace {

using namespace pectin::wifi;
using namespace pectin::wifi::native;
using Action = Wpa2Supplicant::Action;

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        std::abort(); \
    } \
} while (false)

constexpr uint8_t kPmk[32]{1, 2, 3};
constexpr uint8_t kRouter[6]{2, 0, 0, 0, 0, 1};
constexpr uint8_t kStation[6]{2, 0, 0, 0, 0, 2};
// The element that the firmware of the CYW43455 sends first after it starts. The driver asks for capabilities 0.
constexpr uint8_t kSentRsn[]{48, 20, 1, 0, 0, 0x0f, 0xac, 4, 1, 0, 0, 0x0f, 0xac, 4, 1, 0, 0, 0x0f, 0xac, 2, 0x0c, 0};
constexpr ByteView kSent{kSentRsn, sizeof(kSentRsn)};

struct Message1 {
    uint8_t frame[113]{};
    explicit Message1(uint8_t replay) {
        std::copy(kStation, kStation + 6, frame);
        std::copy(kRouter, kRouter + 6, frame + 6);
        const uint8_t header[]{0x88, 0x8e, 2, 3, 0, 95, 2, 0x00, 0x8a, 0, 16};
        std::copy(header, header + sizeof(header), frame + 12);
        frame[30] = replay;
        std::fill(frame + 31, frame + 63, replay);
    }
};

void check_message2(const Wpa2Supplicant::Result &result, const Message1 &message1) {
    const uint8_t *reply = result.reply;
    CHECK(result.action == Action::SendM2 && result.reply_len == 113 + sizeof(kSentRsn));
    CHECK(reply[112] == sizeof(kSentRsn) && std::equal(kSentRsn, kSentRsn + sizeof(kSentRsn), reply + 113));
    CHECK(std::equal(reply + 23, reply + 31, message1.frame + 23));
    uint8_t ptk[48], mic[20], signed_bytes[512]{};
    Wpa2Supplicant::derive_ptk(kPmk, kRouter, kStation, message1.frame + 31, reply + 31, ptk);
    std::copy(reply + 14, reply + result.reply_len, signed_bytes);
    std::fill(signed_bytes + 81, signed_bytes + 97, 0);
    Wpa2Supplicant::hmac_sha1(ptk, 16, signed_bytes, result.reply_len - 14, mic);
    CHECK(std::equal(mic, mic + 16, reply + 95));
}

Action receive(Wpa2Supplicant &wpa2, const Message1 &message, Wpa2Supplicant::Result &result) {
    wpa2.process_eapol({message.frame, sizeof(message.frame)}, nullptr, result);
    return result.action;
}

void test_message1_before_association_request() {
    Wpa2Supplicant wpa2;
    Wpa2Supplicant::Result result;
    const Message1 first(1), second(2), third(3);
    CHECK(wpa2.arm(kPmk, kRouter, kStation, {}, 1));
    CHECK(receive(wpa2, first, result) == Action::None && receive(wpa2, second, result) == Action::None);
    wpa2.set_assoc_rsn(kSent, result);
    check_message2(result, second);
    CHECK(receive(wpa2, third, result) == Action::SendM2);
    check_message2(result, third);
}

void test_message1_after_association_request() {
    Wpa2Supplicant wpa2;
    Wpa2Supplicant::Result result;
    const Message1 message(1);
    CHECK(wpa2.arm(kPmk, kRouter, kStation, {}, 1));
    wpa2.set_assoc_rsn(kSent, result);
    CHECK(result.action == Action::None);
    CHECK(receive(wpa2, message, result) == Action::SendM2);
    check_message2(result, message);
}

void test_new_join_forgets_message1() {
    Wpa2Supplicant wpa2;
    Wpa2Supplicant::Result result;
    CHECK(wpa2.arm(kPmk, kRouter, kStation, {}, 1));
    CHECK(receive(wpa2, Message1(1), result) == Action::None);
    CHECK(wpa2.arm(kPmk, kRouter, kStation, {}, 2));
    wpa2.set_assoc_rsn(kSent, result);
    CHECK(result.action == Action::None);
}

} // namespace

int main() {
    test_message1_before_association_request();
    test_message1_after_association_request();
    test_new_join_forgets_message1();
    std::puts("native Wi-Fi WPA2 handshake tests passed");
}
