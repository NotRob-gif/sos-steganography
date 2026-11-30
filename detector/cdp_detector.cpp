// ============================================================
// CDP-DETECTOR v0.1 - FEATURES, MODEL AND METRICS
// ============================================================

#include "cdp_detector.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace cdp
{
namespace detector
{

const std::array<const char*, FEATURE_COUNT> FEATURE_NAMES =
{
    "bd_balance",
    "pq_balance",
    "q_per_1000",
    "q_not_u_rate",
    "eligible_entropy",
    "unknown_word_rate",
    "swap_fix_rate"
};


// ============================================================
// WORDS AND VOCABULARY
// ============================================================

namespace
{

bool isLetter(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

char lower(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c);
}

// Swap partner for the CDP letter pairs, or 0 if none.
char swapPartner(char c)
{
    switch (c)
    {
    case 'b': return 'd';
    case 'd': return 'b';
    case 'p': return 'q';
    case 'q': return 'p';
    default: return 0;
    }
}

// True if changing exactly one b/d/p/q letter turns the word into
// a vocabulary word.
bool fixableBySingleSwap(const std::string& word, const Vocabulary& vocabulary)
{
    std::string candidate = word;

    for (std::size_t i = 0; i < word.size(); ++i)
    {
        const char partner = swapPartner(word[i]);

        if (partner == 0)
        {
            continue;
        }

        candidate[i] = partner;

        if (vocabulary.count(candidate) != 0)
        {
            return true;
        }

        candidate[i] = word[i];
    }

    return false;
}

} // unnamed namespace


std::vector<std::string> extractWords(const std::string& text)
{
    std::vector<std::string> words;
    std::string current;

    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const unsigned char c = static_cast<unsigned char>(text[i]);

        if (isLetter(c))
        {
            current += lower(c);
        }
        else if (c == '\'' && !current.empty() &&
                 i + 1 < text.size() && isLetter(static_cast<unsigned char>(text[i + 1])))
        {
            // Apostrophe inside a word ("don't").
            current += '\'';
        }
        else if (!current.empty())
        {
            words.push_back(current);
            current.clear();
        }
    }

    if (!current.empty())
    {
        words.push_back(current);
    }

    return words;
}

void addToVocabulary(Vocabulary& vocabulary, const std::string& text)
{
    for (const std::string& word : extractWords(text))
    {
        vocabulary.insert(word);
    }
}


// ============================================================
// FEATURES
// ============================================================

FeatureVector computeFeatures(const std::string& text, const Vocabulary& vocabulary)
{
    std::size_t letters = 0;
    std::size_t b = 0, d = 0, p = 0, q = 0;
    std::size_t qNotFollowedByU = 0;

    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const unsigned char raw = static_cast<unsigned char>(text[i]);

        if (!isLetter(raw))
        {
            continue;
        }

        ++letters;

        switch (lower(raw))
        {
        case 'b': ++b; break;
        case 'd': ++d; break;
        case 'p': ++p; break;
        case 'q':
            ++q;
            if (i + 1 >= text.size() || lower(static_cast<unsigned char>(text[i + 1])) != 'u')
            {
                ++qNotFollowedByU;
            }
            break;
        default: break;
        }
    }

    FeatureVector f{};

    f[0] = (b + d) ? static_cast<double>(b) / static_cast<double>(b + d) : 0.0;
    f[1] = (p + q) ? static_cast<double>(p) / static_cast<double>(p + q) : 0.0;
    f[2] = letters ? 1000.0 * static_cast<double>(q) / static_cast<double>(letters) : 0.0;
    f[3] = q ? static_cast<double>(qNotFollowedByU) / static_cast<double>(q) : 0.0;

    // Shannon entropy of the b/d/p/q letter mix.
    const double total = static_cast<double>(b + d + p + q);
    double entropy = 0.0;

    for (std::size_t count : { b, d, p, q })
    {
        if (count > 0 && total > 0.0)
        {
            const double probability = static_cast<double>(count) / total;
            entropy -= probability * std::log2(probability);
        }
    }

    f[4] = entropy;

    // Word-level features.
    const std::vector<std::string> words = extractWords(text);
    std::size_t unknown = 0;
    std::size_t fixable = 0;

    for (const std::string& word : words)
    {
        if (vocabulary.count(word) != 0)
        {
            continue;
        }

        ++unknown;

        if (fixableBySingleSwap(word, vocabulary))
        {
            ++fixable;
        }
    }

    const double wordCount = static_cast<double>(words.size());
    f[5] = wordCount > 0.0 ? static_cast<double>(unknown) / wordCount : 0.0;
    f[6] = wordCount > 0.0 ? static_cast<double>(fixable) / wordCount : 0.0;

    return f;
}


// ============================================================
// LOGISTIC REGRESSION
// ============================================================

namespace
{

double sigmoid(double x)
{
    return 1.0 / (1.0 + std::exp(-x));
}

FeatureVector standardize(const Model& model, const FeatureVector& features)
{
    FeatureVector z{};

    for (std::size_t i = 0; i < FEATURE_COUNT; ++i)
    {
        z[i] = (features[i] - model.mean[i]) / model.standardDeviation[i];
    }

    return z;
}

} // unnamed namespace


Model train(
    const std::vector<FeatureVector>& features,
    const std::vector<int>& labels,
    const TrainingOptions& options
)
{
    if (features.empty() || features.size() != labels.size())
    {
        throw std::invalid_argument("train: need the same, non-zero number of examples and labels.");
    }

    Model model;
    const double n = static_cast<double>(features.size());

    // 1. Mean and standard deviation of each feature.
    for (std::size_t i = 0; i < FEATURE_COUNT; ++i)
    {
        double sum = 0.0;
        for (const FeatureVector& f : features) { sum += f[i]; }
        model.mean[i] = sum / n;

        double squares = 0.0;
        for (const FeatureVector& f : features) { squares += (f[i] - model.mean[i]) * (f[i] - model.mean[i]); }
        const double sd = std::sqrt(squares / n);

        // A feature that never changes is left with weight 0.
        model.standardDeviation[i] = sd > 1e-12 ? sd : 1.0;
    }

    // 2. Equal total weight for each class.
    std::size_t positives = 0;
    for (int label : labels) { positives += (label == 1) ? 1 : 0; }
    const std::size_t negatives = labels.size() - positives;

    if (positives == 0 || negatives == 0)
    {
        throw std::invalid_argument("train: need both clean and encoded examples.");
    }

    const double positiveWeight = 0.5 / static_cast<double>(positives);
    const double negativeWeight = 0.5 / static_cast<double>(negatives);

    std::vector<FeatureVector> z;
    z.reserve(features.size());
    for (const FeatureVector& f : features) { z.push_back(standardize(model, f)); }

    // 3. Full-batch gradient descent on the weighted log-loss.
    for (int epoch = 0; epoch < options.epochs; ++epoch)
    {
        FeatureVector gradient{};
        double biasGradient = 0.0;

        for (std::size_t k = 0; k < z.size(); ++k)
        {
            double linear = model.bias;
            for (std::size_t i = 0; i < FEATURE_COUNT; ++i) { linear += model.weight[i] * z[k][i]; }

            const double weight = labels[k] == 1 ? positiveWeight : negativeWeight;
            const double error = (sigmoid(linear) - static_cast<double>(labels[k])) * weight;

            for (std::size_t i = 0; i < FEATURE_COUNT; ++i) { gradient[i] += error * z[k][i]; }
            biasGradient += error;
        }

        for (std::size_t i = 0; i < FEATURE_COUNT; ++i)
        {
            model.weight[i] -= options.learningRate * (gradient[i] + options.l2 * model.weight[i]);
        }

        model.bias -= options.learningRate * biasGradient;
    }

    return model;
}

double score(const Model& model, const FeatureVector& features)
{
    const FeatureVector z = standardize(model, features);
    double linear = model.bias;

    for (std::size_t i = 0; i < FEATURE_COUNT; ++i)
    {
        linear += model.weight[i] * z[i];
    }

    return sigmoid(linear);
}

double thresholdForFalsePositiveRate(std::vector<double> cleanScores, double falsePositiveRate)
{
    if (cleanScores.empty())
    {
        throw std::invalid_argument("thresholdForFalsePositiveRate: no clean scores.");
    }

    std::sort(cleanScores.begin(), cleanScores.end());

    // Allow at most floor(rate * n) clean scores strictly above the threshold.
    const std::size_t allowedAbove =
        static_cast<std::size_t>(std::floor(falsePositiveRate * static_cast<double>(cleanScores.size())));

    return cleanScores[cleanScores.size() - 1 - allowedAbove];
}


// ============================================================
// METRICS
// ============================================================

double rocAuc(const std::vector<double>& cleanScores, const std::vector<double>& encodedScores)
{
    if (cleanScores.empty() || encodedScores.empty())
    {
        return 0.0;
    }

    double wins = 0.0;

    for (double encoded : encodedScores)
    {
        for (double clean : cleanScores)
        {
            if (encoded > clean) { wins += 1.0; }
            else if (encoded == clean) { wins += 0.5; }
        }
    }

    return wins / (static_cast<double>(cleanScores.size()) * static_cast<double>(encodedScores.size()));
}

std::array<double, 2> wilsonInterval(std::size_t k, std::size_t n)
{
    if (n == 0)
    {
        return { 0.0, 1.0 };
    }

    const double z = 1.959963984540054;   // 95%
    const double phat = static_cast<double>(k) / static_cast<double>(n);
    const double nn = static_cast<double>(n);
    const double denominator = 1.0 + z * z / nn;
    const double centre = (phat + z * z / (2.0 * nn)) / denominator;
    const double halfWidth = z * std::sqrt(phat * (1.0 - phat) / nn + z * z / (4.0 * nn * nn)) / denominator;

    return { std::max(0.0, centre - halfWidth), std::min(1.0, centre + halfWidth) };
}


// ============================================================
// SAVE / LOAD
// ============================================================

std::string modelToText(const Model& model)
{
    std::ostringstream out;
    out << std::setprecision(17);
    out << "# CDP-Detector v0.1 logistic regression model\n";

    for (std::size_t i = 0; i < FEATURE_COUNT; ++i)
    {
        out << FEATURE_NAMES[i] << " mean " << model.mean[i]
            << " sd " << model.standardDeviation[i]
            << " weight " << model.weight[i] << "\n";
    }

    out << "bias " << model.bias << "\n";
    out << "threshold " << model.threshold << "\n";

    return out.str();
}

Model modelFromText(const std::string& text)
{
    Model model;
    std::istringstream in(text);
    std::string line;
    std::size_t featureIndex = 0;

    while (std::getline(in, line))
    {
        if (line.empty() || line[0] == '#')
        {
            continue;
        }

        std::istringstream fields(line);
        std::string name;
        fields >> name;

        if (name == "bias")
        {
            fields >> model.bias;
        }
        else if (name == "threshold")
        {
            fields >> model.threshold;
        }
        else
        {
            if (featureIndex >= FEATURE_COUNT || name != FEATURE_NAMES[featureIndex])
            {
                throw std::runtime_error("modelFromText: unexpected line: " + line);
            }

            std::string label;
            fields >> label >> model.mean[featureIndex]
                   >> label >> model.standardDeviation[featureIndex]
                   >> label >> model.weight[featureIndex];
            ++featureIndex;
        }
    }

    if (featureIndex != FEATURE_COUNT)
    {
        throw std::runtime_error("modelFromText: missing feature lines.");
    }

    return model;
}

} // namespace detector
} // namespace cdp
