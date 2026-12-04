#pragma once

#include <BECore/RefCounted/RefCounted.h>
#include <Mahjong/Arena/ArenaNetInput.h>

namespace BECore::Mahjong::Arena {

    /// What the network says of every action, in units of `1 / kNetOutputOne`: the higher, the better.
    using NetOutput = Array<int32_t, kNetActionCount>;

    inline constexpr int kNetOutputBits = 12;
    inline constexpr int32_t kNetOutputOne = 1 << kNetOutputBits;

    /// Whole numbers stand for fractions: 1.0 of a weight and of a neuron.
    inline constexpr int kNetWeightBits = 12;
    inline constexpr int kNetNeuronBits = 7;
    /// A neuron is cut to 0 .. this.
    inline constexpr int32_t kNetNeuronMax = 2047;

    inline constexpr StringView kNetFileMagic = "BMNN";
    /// The bounds of a file: more is no network of this game.
    inline constexpr uint32_t kNetMaxFeatures = 16384;
    inline constexpr uint32_t kNetMaxWidth = 4096;
    inline constexpr uint32_t kNetMaxBlocks = 16;

    /**
     * @brief A trained network (`tools/net/`), computed with whole numbers alone: one input gives one output on every platform.
     *
     * The input becomes yes/no features (a number of `NetInput` is at least a threshold), a layer sums the weights of the features that
     * hold into `width` neurons, each block adds to them what its inner layer makes of them, and the last layer gives the output. The
     * file and the arithmetic are written down in `docs/bot-net.md`; `tools/net/model.py` is the same in Python and a test holds the two
     * together bit for bit.
     */
    class ArenaNet : public RefCountedAtomic {
    public:
        /// The network of the bytes of a file. A wrong size, a feature of no input and weights that could overflow the sums are refused.
        [[nodiscard]] static std::expected<IntrusivePtr<const ArenaNet>, String> Parse(Span<const uint8_t> bytes);
        /// `Parse` of the file at `path`; every error names the path.
        [[nodiscard]] static std::expected<IntrusivePtr<const ArenaNet>, String> Read(StringView path);

        /// Writes nothing shared, so every thread may ask.
        [[nodiscard]] NetOutput Evaluate(const NetInput& input) const;

    private:
        /// The feature holds when the number `index` of the input (the planes, then the scalars) is at least `threshold`.
        struct Feature {
            uint16_t index = 0;
            uint16_t threshold = 0;
        };

        /// `outputs` rows of `inputs` weights.
        struct Layer {
            uint32_t inputs = 0;
            uint32_t outputs = 0;
            Vector<int16_t> weights;
            Vector<int32_t> biases;

            /// `out[o]` is the rounded `(weights * in + bias) >> shift`, not cut.
            void Apply(const int16_t* in, int32_t* out, int shift) const;
        };

        struct Block {
            Layer inner;
            Layer outer;
        };

        struct Reader;

        uint32_t _width = 0;
        Vector<Feature> _features;
        /// Per feature, its `_width` weights.
        Vector<int16_t> _featureWeights;
        Vector<int32_t> _featureBiases;
        Vector<Block> _blocks;
        Layer _last;
    };

    /// The listed action the network thinks best, the first listed of equal ones. Draws nothing.
    [[nodiscard]] HandAction ChooseByNet(const TableView& view, const ArenaNet& net);

}  // namespace BECore::Mahjong::Arena
