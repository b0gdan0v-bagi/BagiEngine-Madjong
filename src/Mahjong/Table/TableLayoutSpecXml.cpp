#include "TableLayoutSpecXml.h"

#include <Mahjong/Table/TableLayout.h>
#include <Mahjong/Table/TableRegions.h>
#include <Mahjong/Table/TableSolver.h>
#include <cerrno>
#include <cmath>
#include <cstdlib>

namespace BECore::Mahjong {

    namespace {

        constexpr const char* kRootName = "TableLayout";
        constexpr const char* kShapeElement = "Shape";
        constexpr const char* kSeatElement = "Seat";
        constexpr const char* kWallElement = "Wall";
        constexpr const char* kIndicatorsElement = "Indicators";
        constexpr const char* kPhoneElement = "Phone";
        constexpr const char* kHandElement = "Hand";
        constexpr const char* kMeldsElement = "Melds";
        constexpr const char* kBonusElement = "Bonus";
        constexpr const char* kDiscardsElement = "Discards";
        constexpr const char* kPlateElement = "Plate";
        constexpr const char* kFreeElement = "Free";
        constexpr const char* kTileSolve = "solve";
        constexpr const char* kTileProfile = "profile";
        /// More rows than any pile needs only mean a typo.
        constexpr int kMaxZoneDiscardRows = 24;

        /// One pass over the file: the messages collect in `errors`, each starting with the place (`where`) it was found.
        class SpecReader {
        public:
            Vector<String> errors;

            void Fail(const String& where, const String& what) {
                errors.push_back(Format("TableLayout: {}: {}", where, what));
            }

            /// Every attribute of the element must be one of `allowed`: a typo is an error, not a setting that is ignored.
            void CheckAttributes(const pugi::xml_node& node, const String& where, std::initializer_list<const char*> allowed) {
                for (const pugi::xml_attribute attribute : node.attributes()) {
                    bool known = false;
                    for (const char* name : allowed) {
                        known = known || StringView(attribute.name()) == name;
                    }
                    if (!known) {
                        Fail(where, Format("unknown attribute '{}'", attribute.name()));
                    }
                }
            }

            Optional<float> ReadFloat(const pugi::xml_node& node, const String& where, const char* name, bool required) {
                const pugi::xml_attribute attribute = node.attribute(name);
                if (!attribute) {
                    if (required) {
                        Fail(where, Format("missing attribute '{}'", name));
                    }
                    return std::nullopt;
                }
                const char* text = attribute.value();
                const char* const last = text + std::strlen(text);
                float value = 0.0f;
                const auto [end, parsed] = std::from_chars(text, last, value);
                if (parsed != std::errc() || end != last || !std::isfinite(value)) {
                    Fail(where, Format("attribute '{}': '{}' is not a number", name, text));
                    return std::nullopt;
                }
                return value;
            }

            Optional<float> ReadFraction(const pugi::xml_node& node, const String& where, const char* name, bool required) {
                const Optional<float> value = ReadFloat(node, where, name, required);
                if (value && !(*value >= 0.0f && *value <= 1.0f)) {
                    Fail(where, Format("attribute '{}': {} is outside 0..1", name, node.attribute(name).value()));
                    return std::nullopt;
                }
                return value;
            }

            Optional<int> ReadInt(const pugi::xml_node& node, const String& where, const char* name, int least, int most) {
                const pugi::xml_attribute attribute = node.attribute(name);
                if (!attribute) {
                    return std::nullopt;
                }
                const char* text = attribute.value();
                char* end = nullptr;
                errno = 0;
                const long value = std::strtol(text, &end, 10);
                if (end == text || *end != '\0' || errno == ERANGE) {
                    Fail(where, Format("attribute '{}': '{}' is not a whole number", name, text));
                    return std::nullopt;
                }
                if (value < least || value > most) {
                    Fail(where, Format("attribute '{}': {} is outside {}..{}", name, value, least, most));
                    return std::nullopt;
                }
                return static_cast<int>(value);
            }

            Optional<bool> ReadBool(const pugi::xml_node& node, const String& where, const char* name) {
                const pugi::xml_attribute attribute = node.attribute(name);
                if (!attribute) {
                    return std::nullopt;
                }
                const StringView text = attribute.value();
                if (text == "true" || text == "false") {
                    return text == "true";
                }
                Fail(where, Format("attribute '{}': '{}' is not true or false", name, attribute.value()));
                return std::nullopt;
            }

            /// x, y, w and h: fractions of the design view, all four required.
            ZoneRect ReadRect(const pugi::xml_node& node, const String& where) {
                ZoneRect rect;
                rect.x = ReadFraction(node, where, "x", true).value_or(0.0f);
                rect.y = ReadFraction(node, where, "y", true).value_or(0.0f);
                rect.w = ReadFraction(node, where, "w", true).value_or(0.0f);
                rect.h = ReadFraction(node, where, "h", true).value_or(0.0f);
                return rect;
            }

            StripZone ReadStrip(const pugi::xml_node& node, const String& where) {
                CheckAttributes(node, where, {"x", "y", "w", "h", "align", "spread", "tile", "minTileW"});
                StripZone zone;
                zone.rect = ReadRect(node, where);
                if (const pugi::xml_attribute align = node.attribute("align")) {
                    const StringView text = align.value();
                    if (text == "start") {
                        zone.align = ZoneAlign::Start;
                    } else if (text == "center") {
                        zone.align = ZoneAlign::Center;
                    } else if (text == "end") {
                        zone.align = ZoneAlign::End;
                    } else {
                        Fail(where, Format("attribute 'align': '{}' is not start, center or end", align.value()));
                    }
                }
                zone.spread = ReadBool(node, where, "spread").value_or(false);
                if (const pugi::xml_attribute tile = node.attribute("tile")) {
                    const StringView text = tile.value();
                    if (text == kTileProfile) {
                        zone.profileTile = true;
                    } else if (text != kTileSolve) {
                        Fail(where, Format("attribute 'tile': '{}' is not {} or {}", tile.value(), kTileSolve, kTileProfile));
                    }
                }
                zone.minTileW = ReadInt(node, where, "minTileW", 0, kSolverMaxTileW).value_or(0);
                return zone;
            }

            DiscardZone ReadDiscards(const pugi::xml_node& node, const String& where) {
                CheckAttributes(node, where, {"x", "y", "w", "h", "rows"});
                DiscardZone zone;
                zone.rect = ReadRect(node, where);
                zone.rows = ReadInt(node, where, "rows", 1, kMaxZoneDiscardRows).value_or(kDiscardRowCapacity);
                return zone;
            }

            ZoneRect ReadPlain(const pugi::xml_node& node, const String& where) {
                CheckAttributes(node, where, {"x", "y", "w", "h"});
                return ReadRect(node, where);
            }

            /// `<Free name="..." x y w h/>`: a free-ground region of the shape. The name is kept once per shape and is not empty; the region has
            /// an area (whether it lies on the table is `CheckTableLayoutSpec`'s to say).
            void ReadFree(const pugi::xml_node& node, const String& shapeWhere, ShapeSpec& shape) {
                const pugi::xml_attribute nameAttribute = node.attribute("name");
                const StringView name = nameAttribute.value();
                const String where = name.empty() ? Format("{}, {}", shapeWhere, kFreeElement) : Format("{}, {} '{}'", shapeWhere, kFreeElement, name);
                CheckAttributes(node, where, {"name", "x", "y", "w", "h"});
                const size_t errorsBefore = errors.size();
                FreeRegion region;
                if (!nameAttribute) {
                    Fail(where, "missing attribute 'name'");
                } else if (name.empty()) {
                    Fail(where, "attribute 'name' is empty");
                } else if (name.size() > kMaxRegionNameLength) {
                    Fail(where, Format("attribute 'name': longer than {} characters", kMaxRegionNameLength));
                } else if (IsZoneRegionName(name)) {
                    Fail(where, "the name is that of a zone region (the table publishes it)");
                } else {
                    region.name = RegionName(name.data(), name.size());
                    for (const FreeRegion& known : shape.freeRegions) {
                        if (known.name == region.name) {
                            Fail(where, "the region is given twice");
                        }
                    }
                }
                region.rect = ReadRect(node, where);
                if (errors.size() == errorsBefore && !(region.rect.w > 0.0f && region.rect.h > 0.0f)) {
                    Fail(where, "the region has no area");
                }
                shape.freeRegions.push_back(region);
            }

            /// The children of a `Seat` (or of the `Phone` override): Hand, Melds, Bonus, Discards and Plate, each once.
            void ReadSeatZones(const pugi::xml_node& node, const String& where, SeatSpec& seat) {
                unsigned seen = 0;
                for (const pugi::xml_node child : node.children()) {
                    if (child.type() != pugi::node_element) {
                        continue;
                    }
                    const StringView name = child.name();
                    const String childWhere = Format("{}, {}", where, child.name());
                    unsigned bit = 0;
                    if (name == kHandElement) {
                        bit = 1U;
                        seat.hand = ReadStrip(child, childWhere);
                    } else if (name == kMeldsElement) {
                        bit = 1U << 1;
                        seat.melds = ReadStrip(child, childWhere);
                    } else if (name == kBonusElement) {
                        bit = 1U << 2;
                        seat.bonus = ReadStrip(child, childWhere);
                    } else if (name == kDiscardsElement) {
                        bit = 1U << 3;
                        seat.discards = ReadDiscards(child, childWhere);
                    } else if (name == kPlateElement) {
                        bit = 1U << 4;
                        seat.plate = ReadPlain(child, childWhere);
                    } else {
                        Fail(where, Format("unknown element '{}'", child.name()));
                        continue;
                    }
                    if ((seen & bit) != 0U) {
                        Fail(where, Format("'{}' is given twice", child.name()));
                    }
                    seen |= bit;
                }
                constexpr const char* kNames[] = {kHandElement, kMeldsElement, kBonusElement, kDiscardsElement, kPlateElement};
                for (unsigned index = 0; index < std::size(kNames); ++index) {
                    if ((seen & (1U << index)) == 0U) {
                        Fail(where, Format("'{}' is missing", kNames[index]));
                    }
                }
            }

            void ReadShape(const pugi::xml_node& node, TableShape shape, ShapeSpec& out) {
                const String where = Format("shape '{}'", EnumUtils<TableShape>::ToString(shape));
                CheckAttributes(node, where, {"name", "like", "inset"});
                out.present = true;
                const pugi::xml_attribute like = node.attribute("like");
                if (like) {
                    ReadLikeShape(node, where, like.value(), out);
                    return;
                }
                if (node.attribute("inset")) {
                    Fail(where, "attribute 'inset' is for a shape that is 'like' another");
                }
                unsigned seatsSeen = 0;
                bool wallSeen = false;
                bool indicatorsSeen = false;
                bool phoneSeen = false;
                for (const pugi::xml_node child : node.children()) {
                    if (child.type() != pugi::node_element) {
                        continue;
                    }
                    const StringView name = child.name();
                    if (name == kSeatElement) {
                        ReadSeat(child, where, out, seatsSeen);
                    } else if (name == kWallElement) {
                        const String wallWhere = Format("{}, {}", where, kWallElement);
                        if (wallSeen) {
                            Fail(where, "'Wall' is given twice");
                        }
                        wallSeen = true;
                        out.wall = ReadPlain(child, wallWhere);
                    } else if (name == kIndicatorsElement) {
                        if (indicatorsSeen) {
                            Fail(where, "'Indicators' is given twice");
                        }
                        indicatorsSeen = true;
                        out.indicators = ReadPlain(child, Format("{}, {}", where, kIndicatorsElement));
                    } else if (name == kFreeElement) {
                        ReadFree(child, where, out);
                    } else if (name == kPhoneElement) {
                        const String phoneWhere = Format("{}, {}", where, kPhoneElement);
                        if (phoneSeen) {
                            Fail(where, "'Phone' is given twice");
                        }
                        if (!IsLandscapeLike(shape)) {
                            Fail(phoneWhere, "the phone profile is for the landscape shapes only");
                        }
                        phoneSeen = true;
                        out.hasPhone = true;
                        CheckAttributes(child, phoneWhere, {});
                        ReadSeatZones(child, phoneWhere, out.phone);
                    } else {
                        Fail(where, Format("unknown element '{}'", child.name()));
                    }
                }
                for (int position = 0; position < kSeatCount; ++position) {
                    if ((seatsSeen & (1U << position)) == 0U) {
                        Fail(where, Format("seat {} is missing", position));
                    }
                }
                if (!wallSeen) {
                    Fail(where, "'Wall' is missing");
                }
                if (!indicatorsSeen) {
                    Fail(where, "'Indicators' is missing");
                }
            }

            void ReadLikeShape(const pugi::xml_node& node, const String& where, const char* likeName, ShapeSpec& out) {
                const Optional<TableShape> source = EnumUtils<TableShape>::Cast(likeName);
                if (!source) {
                    Fail(where, Format("attribute 'like': '{}' is not a shape", likeName));
                } else {
                    out.like = true;
                    out.likeShape = *source;
                }
                out.inset = ReadFraction(node, where, "inset", false).value_or(0.0f);
                for (const pugi::xml_node child : node.children()) {
                    if (child.type() == pugi::node_element) {
                        Fail(where, "a shape that is 'like' another has no zones of its own");
                        break;
                    }
                }
            }

            void ReadSeat(const pugi::xml_node& node, const String& shapeWhere, ShapeSpec& shape, unsigned& seatsSeen) {
                CheckAttributes(node, shapeWhere, {"position"});
                const Optional<int> position = ReadInt(node, shapeWhere, "position", 0, kSeatCount - 1);
                if (!position) {
                    if (!node.attribute("position")) {
                        Fail(shapeWhere, "a seat has no attribute 'position'");
                    }
                    return;
                }
                const String where = Format("{}, seat {}", shapeWhere, *position);
                if ((seatsSeen & (1U << *position)) != 0U) {
                    Fail(where, "the seat is given twice");
                }
                seatsSeen |= 1U << *position;
                ReadSeatZones(node, where, shape.seats[static_cast<size_t>(*position)]);
            }
        };

    }  // namespace

    TableLayoutSpecParse ParseTableLayoutSpec(const pugi::xml_node& root) {
        TableLayoutSpecParse parse;
        SpecReader reader;
        pugi::xml_node table = root;
        if (StringView(root.name()) != kRootName) {
            table = root.child(kRootName);
        }
        if (!table) {
            reader.Fail("file", Format("there is no '{}' element", kRootName));
            parse.errors = eastl::move(reader.errors);
            return parse;
        }
        reader.CheckAttributes(table, "TableLayout", {});
        for (const pugi::xml_node child : table.children()) {
            if (child.type() != pugi::node_element) {
                continue;
            }
            if (StringView(child.name()) != kShapeElement) {
                reader.Fail("TableLayout", Format("unknown element '{}'", child.name()));
                continue;
            }
            const char* name = child.attribute("name").value();
            const Optional<TableShape> shape = EnumUtils<TableShape>::Cast(name);
            if (!shape) {
                reader.Fail("TableLayout", Format("shape '{}' is not a shape (Landscape, Portrait, Wide or Narrow)", name));
                continue;
            }
            ShapeSpec& slot = parse.spec.Shape(*shape);
            if (slot.present) {
                reader.Fail("TableLayout", Format("shape '{}' is given twice", name));
                continue;
            }
            reader.ReadShape(child, *shape, slot);
        }
        for (const TableShape shape : EnumUtils<TableShape>::Values()) {
            const ShapeSpec& own = parse.spec.Shape(shape);
            const String where = Format("shape '{}'", EnumUtils<TableShape>::ToString(shape));
            if (!own.present) {
                reader.Fail("TableLayout", Format("{} is missing", where));
            } else if (own.like) {
                const ShapeSpec& source = parse.spec.Shape(own.likeShape);
                if (own.likeShape == shape) {
                    reader.Fail(where, "a shape cannot be 'like' itself");
                } else if (source.present && source.like) {
                    reader.Fail(where, Format("attribute 'like': '{}' is itself 'like' another shape", EnumUtils<TableShape>::ToString(own.likeShape)));
                }
            }
        }
        parse.errors = eastl::move(reader.errors);
        return parse;
    }

    TableLayoutOfferResult OfferTableLayoutSpec(const pugi::xml_node& root, const TableLayoutSpec* inUse) {
        TableLayoutOfferResult result;
        TableLayoutSpecParse parse = ParseTableLayoutSpec(root);
        if (!parse.Ok()) {
            result.outcome = TableLayoutOffer::Rejected;
            result.errors = eastl::move(parse.errors);
            return result;
        }
        if (inUse != nullptr && *inUse == parse.spec) {
            return result;
        }
        result.errors = CheckTableLayoutSpec(parse.spec);
        if (!result.errors.empty()) {
            result.outcome = TableLayoutOffer::Rejected;
            return result;
        }
        result.spec = eastl::move(parse.spec);
        result.outcome = TableLayoutOffer::Applied;
        return result;
    }

}  // namespace BECore::Mahjong
