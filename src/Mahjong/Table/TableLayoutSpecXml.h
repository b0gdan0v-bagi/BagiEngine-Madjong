#pragma once

#include <Mahjong/Table/TableLayoutSpec.h>

namespace BECore::Mahjong {

    /**
     * The reader of `config/TableLayout.xml` (the format is explained in the comments of the file). Every problem is one message that
     * names the shape, the seat, the zone and the attribute, never a silent default. It finds what is wrong with the file's text;
     * whether the table the zones make is sound is `CheckTableLayoutSpec`.
     */
    struct TableLayoutSpecParse {
        TableLayoutSpec spec;
        Vector<String> errors;

        [[nodiscard]] bool Ok() const noexcept {
            return errors.empty();
        }
    };

    /// Reads the spec from the `TableLayout` element, or from a node that has one as a child. Use the spec only when `Ok()`.
    [[nodiscard]] TableLayoutSpecParse ParseTableLayoutSpec(const pugi::xml_node& root);

    // Applied: the file is sound and differs from the spec in use, the result holds it.
    // Unchanged: the file is sound and says what the spec in use says.
    // Rejected: the file does not read or is not a sound table.
    CORE_ENUM(TableLayoutOffer, uint8_t, Applied, Unchanged, Rejected)

    struct TableLayoutOfferResult {
        TableLayoutOffer outcome = TableLayoutOffer::Unchanged;
        Optional<TableLayoutSpec> spec;  // exactly when `Applied`
        Vector<String> errors;           // only when `Rejected`: what `ParseTableLayoutSpec` or `CheckTableLayoutSpec` found
    };

    /// Judges the file against `inUse`, the caller's spec (null for none), and writes nothing: a spec is handed out only when the file
    /// reads with no error, differs from `inUse` and passes `CheckTableLayoutSpec`, so a bad edit never replaces the last good one.
    /// The equal file is answered before the check, so the same document offered again costs a parse and a comparison.
    [[nodiscard]] TableLayoutOfferResult OfferTableLayoutSpec(const pugi::xml_node& root, const TableLayoutSpec* inUse);

}  // namespace BECore::Mahjong
