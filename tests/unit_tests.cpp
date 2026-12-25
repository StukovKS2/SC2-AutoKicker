#include <cstdio>
#include "addresses.h"
#include "banlist.h"
#include "lobby_kick.h"
#include "lobby_name.h"
#include "session.h"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static void BanMatching() {
    sc2::BanList bans;
    CHECK(bans.Set("Ann#111", "left early", "2026-01-01", "1-S2-1-1001"));
    CHECK(bans.Set("Bob", "no code", "2026-01-01"));
    CHECK(!bans.Set("  ", "", "2026-01-01"));
    CHECK(bans.Find("Renamed#999", "1-S2-1-1001") != nullptr);       // The account ID decides.
    CHECK(bans.Find("Ann#111", "1-S2-1-2002") == nullptr);           // Same name, other account.
    CHECK(bans.Find("bob#5", "1-S2-1-3003") != nullptr);             // A plain name is marked...
    CHECK(!sc2::CertainlyBanned(bans, "Bob#5", "1-S2-1-3003", "KS2"));      // ...but never kicked.
    CHECK(sc2::CertainlyBanned(bans, "Renamed#999", "1-S2-1-1001", "KS2"));
    CHECK(sc2::BannedWhileJoining(bans, "Ann#111", "", "KS2"));
    CHECK(!sc2::BannedWhileJoining(bans, "Ann", "", "KS2"));
    sc2::BanList copy;
    copy.Parse(bans.Serialize());
    CHECK(copy.Entries().size() == 2 && copy.Serialize() == bans.Serialize());
    CHECK(sc2::DecodeNote(sc2::EncodeNote("a\nb\\n")) == "a\nb\\n");
}

static void Kicking() {
    sc2::BanList bans;
    bans.Set("Ann#111", "", "2026-01-01", "1-S2-1-1001");
    sc2::LobbySlotsInfo lobby;
    lobby.state = 1; lobby.own = lobby.host = 0;
    const auto put = [&](int i, const char* name, const char* id, uint64_t member) {
        strcpy_s(lobby.slots[i].name, name); strcpy_s(lobby.slots[i].id, id); lobby.slots[i].memberId = member;
    };
    put(0, "Host#1", "1-S2-1-1", 10); put(1, "Cat#2", "1-S2-1-2", 11); put(2, "Ann#111", "1-S2-1-1001", 12);
    sc2::LobbyKicker kicker;
    CHECK(kicker.Next(lobby, bans, "KS2", 1000) == -1);    // Waits for the arrival to settle.
    CHECK(kicker.Next(lobby, bans, "KS2", 1200) == 2);
    CHECK(kicker.Next(lobby, bans, "KS2", 1300) == -1);    // Spaced out.
    CHECK(kicker.Next(lobby, bans, "KS2", 1800) == 2);     // Tries again while they stay.
    lobby.host = 1;                                 // Someone else hosts now.
    CHECK(kicker.Next(lobby, bans, "KS2", 3000) == -1 && kicker.Next(lobby, bans, "KS2", 4000) == -1);
    lobby.host = 0;
    bans.Set("Host#1", "", "2026-01-01", "1-S2-1-1");   // Never yourself.
    bans.Remove("Ann#111", "1-S2-1-1001");
    CHECK(kicker.Next(lobby, bans, "KS2", 5000) == -1 && kicker.Next(lobby, bans, "KS2", 6000) == -1);
}

static void Games() {
    sc2::BanList bans;
    CHECK(bans.Set("Ann#111", "", "d", "1-S2-1-1001", false, {"KS2", " ks2 ", "Direct\\Strike"}));
    CHECK(bans.Entries()[0].games.size() == 2);                       // The same game twice counts once.
    CHECK(!bans.Set("Bob#2", "", "d", "", false, {" "}));             // Banned nowhere is not a ban.
    CHECK(sc2::CertainlyBanned(bans, "Ann#111", "1-S2-1-1001", "kS2"));
    CHECK(!sc2::CertainlyBanned(bans, "Ann#111", "1-S2-1-1001", "Other"));
    CHECK(!sc2::CertainlyBanned(bans, "Ann#111", "1-S2-1-1001", "")); // Unknown game: do not kick.
    CHECK(!sc2::BannedWhileJoining(bans, "Ann#111", "", "Other"));
    CHECK(bans.Set("Cat#3", "", "d", "1-S2-1-1003", true, {"KS2"}));  // Every game, remembering one.
    CHECK(sc2::CertainlyBanned(bans, "Cat#3", "1-S2-1-1003", "Other") && sc2::CertainlyBanned(bans, "Cat#3", "1-S2-1-1003", ""));
    sc2::BanList copy;
    copy.Parse(bans.Serialize());
    CHECK(copy.Serialize() == bans.Serialize() && copy.Entries().size() == 2);
    CHECK(!copy.Entries()[0].everywhere && copy.Entries()[0].games == bans.Entries()[0].games && copy.Entries()[1].everywhere);
    sc2::BanList old;
    old.Parse("Old#9\treason\t2026-01-01\t1-S2-1-9\r\n");            // Lists from before games existed.
    CHECK(old.Entries().size() == 1 && old.Entries()[0].AppliesTo("Anything"));

    sc2::LobbySlotsInfo lobby;
    lobby.state = 1; lobby.own = lobby.host = 0;
    strcpy_s(lobby.slots[0].name, "Host#1"); strcpy_s(lobby.slots[0].id, "1-S2-1-1"); lobby.slots[0].memberId = 10;
    strcpy_s(lobby.slots[1].name, "Ann#111"); strcpy_s(lobby.slots[1].id, "1-S2-1-1001"); lobby.slots[1].memberId = 11;
    sc2::LobbyKicker kicker;
    CHECK(kicker.Next(lobby, bans, "Other", 1000) == -1 && kicker.Next(lobby, bans, "Other", 5000) == -1);
    int kicked = -1;                                                  // The host changed the map.
    for (uint64_t now = 6000; now < 12000 && kicked < 0; now += 100) kicked = kicker.Next(lobby, bans, "KS2", now);
    CHECK(kicked == 1);
    char tagged[] = "<c val=\"FF0000\">KS2</c> 1 < 2";
    sc2::StripTags(tagged);
    CHECK(!std::strcmp(tagged, "KS2 1 < 2"));
}

static void Screens() {
    using sc2ui::ClassifyScreens; using sc2ui::Phase;
    CHECK(ClassifyScreens("") == Phase::Unknown);
    CHECK(ClassifyScreens("{\"activeScreens\":[]}") == Phase::InGame);
    CHECK(ClassifyScreens("{\"activeScreens\":[\"ScreenLoading/ScreenLoading\"]}") == Phase::Loading);
    CHECK(ClassifyScreens("{\"activeScreens\":[\"ScreenForegroundSC2/ScreenForegroundSC2\",\"ScreenBattleLobby/ScreenBattleLobby\"]}") == Phase::Lobby);
    CHECK(ClassifyScreens("{\"activeScreens\":[\"ScreenScore/ScreenScore\",\"ScreenCustom/ScreenCustom\"]}") == Phase::Score);
    CHECK(ClassifyScreens("{\"activeScreens\": [\"ScreenHome\\/ScreenHome\"]}") == Phase::Menu);
}

static void Names() {
    char text[] = "Kerrigan Survival 2", output[128];
    unsigned char object[16]{};
    uint32_t length = 19 << 2, flags = 0x53;
    const char* pointer = text;
    std::memcpy(object, &length, 4); std::memcpy(object + 4, &flags, 4); std::memcpy(object + 8, &pointer, 8);
    CHECK(sc2::DecodeSc2String(object, output, sizeof(output)) && !std::strcmp(output, text));
    length = 1;                                     // What SC2 leaves behind after a lobby closes.
    std::memcpy(object, &length, 4);
    CHECK(!sc2::DecodeSc2String(object, output, sizeof(output)) && !output[0]);
    length = 3 << 2; flags = 0x21;                  // Short text is kept inside the object.
    std::memcpy(object, &length, 4); std::memcpy(object + 4, &flags, 4); std::memcpy(object + 8, "KS2", 4);
    CHECK(sc2::DecodeSc2String(object, output, sizeof(output)) && !std::strcmp(output, "KS2"));
    char name[64];
    const char toon[] = "[Toon(m_name:Ann#111,m_region:1)]";
    CHECK(sc2::ParseToon(toon, sizeof(toon) - 1, name) && !std::strcmp(name, "Ann#111"));
}

// Builds fake code holding every pattern, as a patched SC2 with moved addresses would.
static void Finding() {
    using sc2::Item;
    std::vector<uint8_t> text(0x20000, 0xcc);
    size_t at = 0x100;
    std::vector<size_t> places;
    const uint32_t textAt = 0x1000, image = 0x100000;
    const auto target = [](Item item) { return 0x40000u + uint32_t(item) * 0x100u; };
    const auto point = [&](size_t place, int offset, uint32_t to) {
        const int32_t relative = int32_t(to) - int32_t(textAt + place + offset + 4);
        std::memcpy(text.data() + place + offset, &relative, 4);
    };
    size_t kick = 0;
    for (const auto& signature : sc2::kSignatures) {
        const sc2::Pattern pattern(signature.pattern);
        if (signature.item == Item::OpenState) { places.push_back(kick); point(kick, signature.offset, target(Item::OpenState)); continue; }
        if (signature.item == Item::Kick) kick = at;
        std::copy(pattern.bytes.begin(), pattern.bytes.end(), text.begin() + at);
        if (signature.offset >= 0) point(at, signature.offset, target(signature.item));
        places.push_back(at);
        at += pattern.bytes.size() + 37;
    }
    const auto find = [&] { return sc2::FindAddresses(text.data(), text.size(), textAt, image); };
    const auto all = find();
    CHECK(all.Complete() && all[Item::Kick] == textAt + kick);
    for (int i = 1; i < int(Item::Count); ++i) CHECK(all.at[i] == target(Item(i)));

    const auto saved = text;
    text[kick + 0x60] ^= 1;                     // The kick function changed: no kicking, but the lobby still works.
    CHECK(!find().CanKick() && find().Lobby());
    text = saved;
    for (size_t i = 0; i < places.size(); ++i) if (sc2::kSignatures[i].item == Item::MemberList) {
        point(places[i], sc2::kSignatures[i].offset, 0x50000);   // Patterns disagree: trust neither.
        break;
    }
    CHECK(!find().Members() && find().Slots());
    text = saved;
    std::copy(text.begin() + kick, text.begin() + kick + 0xd0, text.begin() + 0x10000);   // Found twice: not certain.
    CHECK(!find()[Item::Kick]);
    std::fill(text.begin(), text.end(), uint8_t(0));
    CHECK(!find().Lobby());
}

int main() {
    Finding(); BanMatching(); Kicking(); Games(); Screens(); Names();
    std::printf(failures ? "%d checks failed\n" : "All checks passed\n", failures);
    return failures != 0;
}
