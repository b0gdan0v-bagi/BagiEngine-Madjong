#include "ComputerNet.h"

#include <BECore/File/File.h>
#include <EASTL/sort.h>
#include <Mahjong/Game/ComputerTurn.h>

namespace BECore::Mahjong {

    namespace {

        constexpr size_t kInputNumbers = kNetPlaneCount * kKindCount + kNetScalarCount;

        /// The neurons of the two places a block works on, on the stack: the widest layer is bounded by the file's reader.
        using Neurons = Array<int16_t, kNetMaxWidth>;
        using Sums = Array<int32_t, kNetMaxWidth>;

        int32_t ShiftRounded(int32_t value, int shift) {
            return (value + (1 << (shift - 1))) >> shift;
        }

        int16_t CutNeuron(int32_t value) {
            return static_cast<int16_t>(eastl::clamp(value, 0, kNetNeuronMax));
        }

        /// The room a sum leaves for its rounding and the neuron it is added to.
        constexpr int64_t kSumMax = std::numeric_limits<int32_t>::max() / 2;

        constexpr int32_t kPackedMax = std::numeric_limits<int8_t>::max();

    }  // namespace

    struct ComputerNet::Reader {
        Span<const uint8_t> bytes;
        size_t at = 0;
        bool packed = false;
        bool failed = false;

        template <typename T>
        Vector<T> Numbers(size_t count) {
            Vector<T> numbers;
            if (failed || (bytes.size() - at) / sizeof(T) < count) {
                failed = true;
                return numbers;
            }
            numbers.resize(count);
            std::memcpy(numbers.data(), bytes.data() + at, count * sizeof(T));
            at += count * sizeof(T);
            return numbers;
        }

        uint32_t Number() {
            const Vector<uint32_t> one = Numbers<uint32_t>(1);
            return one.empty() ? 0 : one.front();
        }

        /// `rows` rows of `length` weights in the form of the file; a packed row is multiplied out, so nothing after the reader knows the form.
        Vector<int16_t> Weights(size_t rows, size_t length) {
            if (!packed) {
                return Numbers<int16_t>(rows * length);
            }
            Vector<int16_t> weights;
            // Before the reservation: the counts of a file are not trusted
            if (failed || (bytes.size() - at) / (sizeof(uint16_t) + length) < rows) {
                failed = true;
                return weights;
            }
            weights.reserve(rows * length);
            for (size_t row = 0; !failed && row < rows; ++row) {
                const Vector<uint16_t> step = Numbers<uint16_t>(1);
                failed = failed || step.front() == 0;
                for (const int8_t stored : Numbers<int8_t>(length)) {
                    const int32_t weight = static_cast<int32_t>(stored) * step.front();
                    failed = failed || weight < std::numeric_limits<int16_t>::min() || weight > std::numeric_limits<int16_t>::max();
                    weights.push_back(static_cast<int16_t>(weight));
                }
            }
            return weights;
        }

        /// A layer whose inputs are neurons; an output that could leave the sums fails the file.
        Layer ReadLayer(uint32_t inputs, uint32_t outputs) {
            Layer layer{inputs, outputs, Weights(outputs, inputs), Numbers<int32_t>(outputs)};
            for (uint32_t output = 0; !failed && output < outputs; ++output) {
                int64_t most = std::abs(static_cast<int64_t>(layer.biases[output]));
                for (uint32_t input = 0; input < inputs; ++input) {
                    most += std::abs(static_cast<int64_t>(layer.weights[static_cast<size_t>(output) * inputs + input])) * kNetNeuronMax;
                }
                failed = most > kSumMax;
            }
            return layer;
        }
    };

    struct ComputerNet::Writer {
        Vector<uint8_t> bytes;

        void Raw(const void* data, size_t size) {
            const uint8_t* first = static_cast<const uint8_t*>(data);
            bytes.insert(bytes.end(), first, first + size);
        }

        template <typename T>
        void Number(T value) {
            Raw(&value, sizeof(value));
        }

        template <typename T>
        void Numbers(const Vector<T>& numbers) {
            Raw(numbers.data(), numbers.size() * sizeof(T));
        }

        /**
         * @brief Rows of `length` weights as the packed form has them: the step of the row, then every weight over it, rounded half away
         * from zero in whole numbers alone.
         *
         * The step is the smallest that brings the largest weight of the row into 8 bits. A stored weight is also held to what times the
         * step stays in 16 bits.
         */
        void PackedRows(const Vector<int16_t>& weights, size_t length) {
            for (size_t first = 0; first < weights.size(); first += length) {
                const Span<const int16_t> row(weights.data() + first, length);
                int32_t largest = 0;
                for (const int16_t weight : row) {
                    largest = eastl::max(largest, std::abs(static_cast<int32_t>(weight)));
                }
                const int32_t step = eastl::max<int32_t>(1, (largest + kPackedMax - 1) / kPackedMax);
                const int32_t most = eastl::min<int32_t>(kPackedMax, std::numeric_limits<int16_t>::max() / step);
                Number(static_cast<uint16_t>(step));
                for (const int16_t weight : row) {
                    const int32_t magnitude = eastl::min((2 * std::abs(static_cast<int32_t>(weight)) + step) / (2 * step), most);
                    Number(static_cast<int8_t>(weight < 0 ? -magnitude : magnitude));
                }
            }
        }

        void PackedLayer(const Layer& layer) {
            PackedRows(layer.weights, layer.inputs);
            Numbers(layer.biases);
        }
    };

    void ComputerNet::Layer::Apply(const int16_t* in, int32_t* out, int shift) const {
        const int16_t* row = weights.data();
        for (uint32_t output = 0; output < outputs; ++output, row += inputs) {
            int32_t sum = biases[output];
            for (uint32_t input = 0; input < inputs; ++input) {
                sum += static_cast<int32_t>(row[input]) * in[input];
            }
            out[output] = ShiftRounded(sum, shift);
        }
    }

    std::expected<IntrusivePtr<const ComputerNet>, String> ComputerNet::Parse(Span<const uint8_t> bytes) {
        const auto begins = [bytes](StringView magic) { return bytes.size() >= magic.size() && std::memcmp(bytes.data(), magic.data(), magic.size()) == 0; };
        const bool packed = begins(kNetPackedMagic);
        if (!packed && !begins(kNetFileMagic)) {
            return std::unexpected(Format("no network file: it begins with neither {} nor {}", kNetFileMagic, kNetPackedMagic));
        }
        static_assert(kNetFileMagic.size() == kNetPackedMagic.size());
        Reader reader{bytes, kNetFileMagic.size(), packed};
        const uint32_t version = reader.Number();
        const uint32_t numbers = reader.Number();
        const uint32_t actions = reader.Number();
        const uint32_t features = reader.Number();
        const uint32_t width = reader.Number();
        const uint32_t inner = reader.Number();
        const uint32_t blocks = reader.Number();
        if (version != kNetInputVersion || numbers != kInputNumbers || actions != static_cast<uint32_t>(kNetActionCount)) {
            return std::unexpected(Format("a network of input version {} with {} numbers and {} actions, this program has version {} with {} and {}", version, numbers, actions, kNetInputVersion,
                                          kInputNumbers, kNetActionCount));
        }
        if (features == 0 || features > kNetMaxFeatures || width == 0 || width > kNetMaxWidth || inner == 0 || inner > kNetMaxWidth || blocks > kNetMaxBlocks) {
            return std::unexpected(Format("{} features, {} neurons, {} inner ones and {} blocks are outside the bounds", features, width, inner, blocks));
        }
        IntrusivePtr<ComputerNet> net(new ComputerNet);
        net->_width = width;
        net->_inner = inner;
        const Vector<uint16_t> pairs = reader.Numbers<uint16_t>(static_cast<size_t>(features) * 2);
        for (size_t pair = 0; pair < pairs.size(); pair += 2) {
            if (pairs[pair] >= kInputNumbers) {
                return std::unexpected(Format("the feature {} reads the number {} of an input of {}", pair / 2, pairs[pair], kInputNumbers));
            }
            net->_features.push_back({pairs[pair], pairs[pair + 1]});
        }
        net->_featureWeights = reader.Weights(features, width);
        net->_featureBiases = reader.Numbers<int32_t>(width);
        for (uint32_t neuron = 0; !reader.failed && neuron < width; ++neuron) {
            int64_t most = std::abs(static_cast<int64_t>(net->_featureBiases[neuron]));
            for (uint32_t feature = 0; feature < features; ++feature) {
                most += std::abs(static_cast<int64_t>(net->_featureWeights[static_cast<size_t>(feature) * width + neuron]));
            }
            reader.failed = most > kSumMax;
        }
        for (uint32_t block = 0; block < blocks; ++block) {
            Layer first = reader.ReadLayer(width, inner);
            Layer second = reader.ReadLayer(inner, width);
            net->_blocks.push_back({eastl::move(first), eastl::move(second)});
        }
        net->_last = reader.ReadLayer(width, actions);
        if (reader.failed || reader.at != bytes.size()) {
            return std::unexpected(Format("the file is cut, too long, has a step of 0, a weight outside 16 bits or weights that overflow a sum ({} bytes)", bytes.size()));
        }
        return IntrusivePtr<const ComputerNet>(net.Get());
    }

    std::expected<IntrusivePtr<const ComputerNet>, String> ComputerNet::Read(StringView path) {
        const std::expected<Vector<uint8_t>, String> bytes = ReadFileBytes(path);
        if (!bytes.has_value()) {
            return std::unexpected(Format("\"{}\": {}", path, bytes.error()));
        }
        std::expected<IntrusivePtr<const ComputerNet>, String> net = Parse(*bytes);
        if (!net.has_value()) {
            return std::unexpected(Format("\"{}\": {}", path, net.error()));
        }
        return net;
    }

    std::expected<Vector<uint8_t>, String> ComputerNet::Pack() const {
        Writer writer;
        writer.Raw(kNetPackedMagic.data(), kNetPackedMagic.size());
        for (const uint32_t number : {kNetInputVersion, static_cast<uint32_t>(kInputNumbers), static_cast<uint32_t>(kNetActionCount), static_cast<uint32_t>(_features.size()), _width, _inner,
                                      static_cast<uint32_t>(_blocks.size())}) {
            writer.Number(number);
        }
        for (const Feature& feature : _features) {
            writer.Number(feature.index);
            writer.Number(feature.threshold);
        }
        writer.PackedRows(_featureWeights, _width);
        writer.Numbers(_featureBiases);
        for (const Block& block : _blocks) {
            writer.PackedLayer(block.inner);
            writer.PackedLayer(block.outer);
        }
        writer.PackedLayer(_last);
        // Rounding can raise a magnitude, so the bounds of the sums are asked again
        if (const std::expected<IntrusivePtr<const ComputerNet>, String> read = Parse(writer.bytes); !read.has_value()) {
            return std::unexpected(Format("the packed network is refused: {}", read.error()));
        }
        return eastl::move(writer.bytes);
    }

    NetOutput ComputerNet::Evaluate(const NetInput& input) const {
        Sums sums;
        Neurons neurons;
        Neurons inner;
        eastl::copy(_featureBiases.begin(), _featureBiases.end(), sums.begin());
        const int16_t* weights = _featureWeights.data();
        for (const Feature& feature : _features) {
            const uint8_t number = feature.index < input.planes.size() ? input.planes[feature.index] : input.scalars[feature.index - input.planes.size()];
            if (number >= feature.threshold) {
                for (uint32_t neuron = 0; neuron < _width; ++neuron) {
                    sums[neuron] += weights[neuron];
                }
            }
            weights += _width;
        }
        for (uint32_t neuron = 0; neuron < _width; ++neuron) {
            neurons[neuron] = CutNeuron(ShiftRounded(sums[neuron], kNetWeightBits - kNetNeuronBits));
        }
        for (const Block& block : _blocks) {
            block.inner.Apply(neurons.data(), sums.data(), kNetWeightBits);
            for (uint32_t neuron = 0; neuron < block.inner.outputs; ++neuron) {
                inner[neuron] = CutNeuron(sums[neuron]);
            }
            block.outer.Apply(inner.data(), sums.data(), kNetWeightBits);
            for (uint32_t neuron = 0; neuron < _width; ++neuron) {
                neurons[neuron] = CutNeuron(neurons[neuron] + sums[neuron]);
            }
        }
        NetOutput output;
        _last.Apply(neurons.data(), output.data(), kNetWeightBits + kNetNeuronBits - kNetOutputBits);
        return output;
    }

    HandAction ChooseByNet(const TableView& view, const ComputerNet& net) {
        ASSERT(!view.legal.empty());
        if (view.legal.size() == 1) {
            return view.legal.front();
        }
        const NetOutput output = net.Evaluate(MakeNetInput(view));
        const HandAction* best = nullptr;
        int32_t most = 0;
        for (const HandAction& action : view.legal) {
            // A computer never aborts the hand; a discard is always listed beside it.
            if (action.kind == ActionKind::AbortDraw || WastesRedFive(view, action)) {
                continue;
            }
            const int32_t value = output[static_cast<size_t>(NetActionIndex(view, action))];
            if (best == nullptr || value > most) {
                best = &action;
                most = value;
            }
        }
        return *best;
    }

    Vector<HandAction> RankByNet(const TableView& view, const ComputerNet& net) {
        ASSERT(!view.legal.empty());
        if (view.legal.size() == 1) {
            return view.legal;
        }
        const NetOutput output = net.Evaluate(MakeNetInput(view));
        struct Ranked {
            int32_t value = 0;
            size_t listed = 0;
        };
        Vector<Ranked> ranked;
        ranked.reserve(view.legal.size());
        for (size_t i = 0; i < view.legal.size(); ++i) {
            if (!WastesRedFive(view, view.legal[i])) {
                ranked.push_back({output[static_cast<size_t>(NetActionIndex(view, view.legal[i]))], i});
            }
        }
        eastl::sort(ranked.begin(), ranked.end(), [](const Ranked& a, const Ranked& b) { return a.value != b.value ? a.value > b.value : a.listed < b.listed; });
        Vector<HandAction> actions;
        actions.reserve(ranked.size());
        for (const Ranked& entry : ranked) {
            actions.push_back(view.legal[entry.listed]);
        }
        return actions;
    }

}  // namespace BECore::Mahjong
