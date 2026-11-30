// ============================================================
// CDP-DETECTOR v0.1 - FEATURES, MODEL AND METRICS
// ============================================================
//
// A defensive steganalysis detector for CDP: given a piece of
// text, estimate whether hidden data was embedded with b<->d
// and p<->q substitutions.
//
// How it works:
//
//   1. Measure a few simple features of the text (letter
//      balances, unusual "q", words that are not real words, ...).
//   2. A logistic-regression model turns the features into a
//      score between 0 (looks clean) and 1 (looks encoded).
//   3. A threshold, chosen on training data, turns the score
//      into a yes/no decision.
//
// Nothing here needs CSPICE, so CDP-Tests can check it on every
// platform. The experiments live in detector/Main.cpp.
//

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace cdp
{
namespace detector
{
    // --------------------------------------------------------
    // FEATURES
    // --------------------------------------------------------

    const std::size_t FEATURE_COUNT = 7;

    // Names in the same order as the feature vector.
    extern const std::array<const char*, FEATURE_COUNT> FEATURE_NAMES;

    using FeatureVector = std::array<double, FEATURE_COUNT>;

    // The words a "normal" text is expected to use, learned from
    // clean training covers only. Lower-case letters only.
    using Vocabulary = std::unordered_set<std::string>;

    // Splits text into lower-case words made of the letters a-z
    // (and apostrophes inside words). Other characters separate
    // words.
    std::vector<std::string> extractWords(const std::string& text);

    // Adds every word of the text to the vocabulary.
    void addToVocabulary(Vocabulary& vocabulary, const std::string& text);

    // The seven features:
    //
    //   0 bd_balance        b / (b + d)
    //   1 pq_balance        p / (p + q)
    //   2 q_per_1000        q letters per 1,000 letters
    //   3 q_not_u_rate      share of q's NOT followed by u
    //   4 eligible_entropy  Shannon entropy over b, d, p, q (bits)
    //   5 unknown_word_rate share of words not in the vocabulary
    //   6 swap_fix_rate     share of words that are unknown but
    //                       become known after one b<->d or p<->q
    //                       swap (per word)
    FeatureVector computeFeatures(const std::string& text, const Vocabulary& vocabulary);


    // --------------------------------------------------------
    // LOGISTIC REGRESSION
    // --------------------------------------------------------
    //
    // score = 1 / (1 + e^-(bias + sum of weight_i * z_i))
    //
    // where z_i is feature i "standardized": (value - mean) / sd,
    // using the mean and standard deviation of the training data.
    //
    struct Model
    {
        FeatureVector mean{};
        FeatureVector standardDeviation{};
        FeatureVector weight{};
        double bias = 0.0;
        double threshold = 0.5;   // score above this = "encoded"
    };

    struct TrainingOptions
    {
        int epochs = 3000;
        double learningRate = 0.5;
        double l2 = 0.001;        // small penalty that keeps weights finite
    };

    // Trains on labelled examples (label 1 = encoded, 0 = clean).
    // Both classes get equal total weight, even if one class has
    // more examples. Fully deterministic: weights start at zero
    // and plain (full-batch) gradient descent is used.
    Model train(
        const std::vector<FeatureVector>& features,
        const std::vector<int>& labels,
        const TrainingOptions& options = TrainingOptions()
    );

    double score(const Model& model, const FeatureVector& features);

    // Threshold such that at most "falsePositiveRate" of the given
    // clean scores are above it.
    double thresholdForFalsePositiveRate(std::vector<double> cleanScores, double falsePositiveRate);


    // --------------------------------------------------------
    // METRICS
    // --------------------------------------------------------

    // Area under the ROC curve: the chance that a random encoded
    // text scores higher than a random clean text (ties count
    // half). 0.5 = guessing, 1.0 = perfect separation.
    double rocAuc(const std::vector<double>& cleanScores, const std::vector<double>& encodedScores);

    // 95% Wilson confidence interval for a proportion k/n.
    // Returns {low, high}; useful when n is small.
    std::array<double, 2> wilsonInterval(std::size_t k, std::size_t n);

    // Save / load a model as plain text (one value per line, with names).
    std::string modelToText(const Model& model);
    Model modelFromText(const std::string& text);
}
}
