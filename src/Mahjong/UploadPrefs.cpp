#include "UploadPrefs.h"

#include <BECore/File/File.h>
#include <BECore/File/TextReader.h>
#include <BECore/Save/SaveStorage.h>
#include <Mahjong/Online/TextEntry.h>
#include <Rooms/RoomLimits.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kConsentKey = "consent";
        constexpr StringView kNicknameKey = "nickname";
        constexpr StringView kUnasked = "unasked";
        constexpr StringView kGranted = "granted";
        constexpr StringView kDeclined = "declined";
        constexpr char kLineEnd = '\n';
        constexpr char kCarriageReturn = '\r';
        constexpr char kAssign = '=';

        Optional<UploadConsent> ConsentFromText(StringView text) {
            if (text == kUnasked) {
                return UploadConsent::Unasked;
            }
            if (text == kGranted) {
                return UploadConsent::Granted;
            }
            if (text == kDeclined) {
                return UploadConsent::Declined;
            }
            return std::nullopt;
        }

        StringView ConsentText(UploadConsent consent) {
            switch (consent) {
                case UploadConsent::Granted:
                    return kGranted;
                case UploadConsent::Declined:
                    return kDeclined;
                case UploadConsent::Unasked:
                    break;
            }
            return kUnasked;
        }

        /// One limit for the field and the log: a nickname the field keeps is one the log reads (`Replace` refuses a longer one).
        static_assert(kMaxMatchLogNicknameBytes == RoomLimits::kMaxNameBytes, "the name field and the match log share one limit");

        /// The nickname as the name field would keep it: empty when the field would refuse it
        String CleanNickname(StringView text) {
            TextEntry entry(TextEntry::Kind::Name);
            if (!entry.Replace(text)) {
                return {};
            }
            return entry.Text();
        }

        Path FileOf(const Path& directory) {
            return directory / kUploadPrefsFile;
        }

    }  // namespace

    UploadPrefs ParseUploadPrefs(StringView text) {
        if (text.size() > kMaxUploadPrefsBytes) {
            return {};
        }
        Optional<UploadConsent> consent;
        Optional<String> nickname;
        TextReader reader(text);
        while (const Optional<StringView> read = reader.ReadLine()) {
            StringView line = *read;
            // ReadLine drops the '\r' of a CRLF end only: a last line with no end of line still has its own
            const bool unterminated = reader.AtEnd() && !text.ends_with(kLineEnd);
            if (unterminated && line.ends_with(kCarriageReturn)) {
                line.remove_suffix(1);
            }
            if (line.empty()) {
                continue;
            }
            const size_t assign = line.find(kAssign);
            if (assign == StringView::npos) {
                return {};
            }
            const StringView key = line.substr(0, assign);
            const StringView value = line.substr(assign + 1);
            if (key == kConsentKey && !consent.has_value()) {
                consent = ConsentFromText(value);
                if (!consent.has_value()) {
                    return {};
                }
            } else if (key == kNicknameKey && !nickname.has_value()) {
                nickname = CleanNickname(value);
            } else {
                return {};
            }
        }
        if (!consent.has_value()) {
            return {};
        }
        UploadPrefs prefs;
        prefs.consent = *consent;
        if (nickname.has_value()) {
            prefs.nickname = *nickname;
        }
        return prefs;
    }

    String FormatUploadPrefs(const UploadPrefs& prefs) {
        String text;
        text.append(kConsentKey.data(), kConsentKey.size());
        text.push_back(kAssign);
        const StringView consentText = ConsentText(prefs.consent);
        text.append(consentText.data(), consentText.size());
        text.push_back(kLineEnd);
        const String nickname = CleanNickname(prefs.nickname);
        if (!nickname.empty()) {
            text.append(kNicknameKey.data(), kNicknameKey.size());
            text.push_back(kAssign);
            text.append(nickname);
            text.push_back(kLineEnd);
        }
        return text;
    }

    UploadPrefs LoadUploadPrefs(const Path& directory) {
        if (directory.Empty()) {
            return {};
        }
        // A file over the limit is refused before it is read, and reads as the defaults like any damaged one
        const std::expected<String, String> text = ReadTextFile(FileOf(directory), kMaxUploadPrefsBytes);
        if (!text) {
            return {};
        }
        return ParseUploadPrefs(*text);
    }

    bool StoreUploadPrefs(const Path& directory, const UploadPrefs& prefs) {
        if (directory.Empty()) {
            return false;
        }
        if (!WriteFileAtomically(FileOf(directory), FormatUploadPrefs(prefs))) {
            return false;
        }
        NotifySaveChanged();
        return true;
    }

    Path UploadPrefsFolder() {
        return PersistentSaveDirectory();
    }

}  // namespace BECore::Mahjong
