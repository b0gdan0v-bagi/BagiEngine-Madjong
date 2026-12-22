#pragma once

#include <BECore/UI/UIStrings.h>
#include <BECore/Utils/EnumUtils.h>

namespace BECore::Mahjong {

    /// What the field of a `TextEntry` holds: a room code or a player's name.
    CORE_ENUM(TextEntryKind, uint8_t, Code, Name)

    /**
     * @brief The text of one form field of the online screens: a room code or a player's name. Plain C++, no SDL, ImGui or scene.
     *
     * The text fields of the online forms and of the nickname (`Options`) hand their whole value to `Replace`, which goes through `Append` and
     * refuses anything the field cannot hold. A code is upper case of the room alphabet (`RoomLimits::kRoomCodeAlphabet`); a name is bounded
     * by the server's limit (`RoomLimits::kMaxNameBytes`, `SanitizePlayerName`), takes the Latin and the Russian letters in any language of
     * the game and is kept as typed.
     *
     * The text keeps its capacity, so typing allocates nothing once it has grown.
     */
    class TextEntry {
    public:
        using Kind = TextEntryKind;

        explicit TextEntry(Kind kind);

        [[nodiscard]] bool operator==(const TextEntry& other) const = default;

        [[nodiscard]] Kind GetKind() const {
            return _kind;
        }

        /// @p character is exactly one UTF-8 character, folded to upper case for a code. False, nothing changed, for a character outside the
        /// kind's set or past the limit.
        bool Append(StringView character);

        void Clear();

        /// All or nothing: false and no change unless every character is accepted and it fits.
        bool Replace(StringView text);

        [[nodiscard]] const String& Text() const {
            return _text;
        }

        /// A code of `RoomLimits::kRoomCodeLength`; a name that `SanitizePlayerName` accepts.
        [[nodiscard]] bool IsComplete() const;

        /// A hostile clipboard is not scanned beyond this.
        static constexpr size_t kMaxPasteBytes = 1024;

        /// The room code in a pasted @p text, or nothing. A code with spaces or dashes, or longer than needed (cut), is the code itself; a
        /// sentence is searched for the one word that can be a code. **None, or two, is refused, never guessed**: an English word like
        /// "hands" can be one, and a wrong guess joins a stranger's room. Text over `kMaxPasteBytes` and a non-ASCII letter are refused.
        [[nodiscard]] static Optional<String> CleanRoomCode(StringView text);

        [[nodiscard]] static String DefaultName(const UIStrings& strings);

    private:
        Kind _kind;
        String _text;
    };

}  // namespace BECore::Mahjong
