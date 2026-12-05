#include "ComputerNet.h"

#include <BECore/File/File.h>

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

    }  // namespace

    struct ComputerNet::Reader {
        Span<const uint8_t> bytes;
        size_t at = 0;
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

        /// A layer whose inputs are neurons; an output that could leave the sums fails the file.
        Layer ReadLayer(uint32_t inputs, uint32_t outputs) {
            Layer layer{inputs, outputs, Numbers<int16_t>(static_cast<size_t>(inputs) * outputs), Numbers<int32_t>(outputs)};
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
        if (bytes.size() < kNetFileMagic.size() || std::memcmp(bytes.data(), kNetFileMagic.data(), kNetFileMagic.size()) != 0) {
            return std::unexpected(Format("no network file: it does not begin with {}", kNetFileMagic));
        }
        Reader reader{bytes, kNetFileMagic.size()};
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
        const Vector<uint16_t> pairs = reader.Numbers<uint16_t>(static_cast<size_t>(features) * 2);
        for (size_t pair = 0; pair < pairs.size(); pair += 2) {
            if (pairs[pair] >= kInputNumbers) {
                return std::unexpected(Format("the feature {} reads the number {} of an input of {}", pair / 2, pairs[pair], kInputNumbers));
            }
            net->_features.push_back({pairs[pair], pairs[pair + 1]});
        }
        net->_featureWeights = reader.Numbers<int16_t>(static_cast<size_t>(features) * width);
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
            return std::unexpected(Format("the file is cut, too long or has weights that overflow ({} bytes)", bytes.size()));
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
            const int32_t value = output[static_cast<size_t>(NetActionIndex(view, action))];
            if (best == nullptr || value > most) {
                best = &action;
                most = value;
            }
        }
        return *best;
    }

}  // namespace BECore::Mahjong
