// ============================================================
// CDP-DETECTOR v0.1 - PHASE 3 EXPERIMENTS
// ============================================================
//
// Measures how well simple statistics can tell clean text from
// CDP-encoded text.
//
// Experiment (--dataset gutenberg or synthetic):
//
//   1. Split covers into TRAIN and TEST by book (Gutenberg) or by
//      file (synthetic). No book is in both.
//   2. Build a vocabulary from the clean TRAIN covers. Each TRAIN
//      cover is scored with a vocabulary that leaves out its own
//      book, so training sees the same situation as testing.
//   3. Make encoded versions of every cover for each payload
//      configuration (size x plaintext/random, plus a 640-byte
//      random frame like Phase 4).
//   4. Train one logistic-regression detector on TRAIN (clean vs
//      all configurations), and choose the threshold that flags
//      at most 1% of clean TRAIN covers.
//   5. Report, on TEST only: detection rate, false-positive rate,
//      balanced accuracy and ROC AUC per configuration, plus how
//      many letters each configuration changes.
//
// Everything is deterministic for a given --seed.
//
// Other mode:
//   --score FILE --model MODEL   score one text file
//

#include "cdp_detector.h"
#include "../cdp_cli.h"
#include "../cdp_core.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace det = cdp::detector;


// ============================================================
// DATA
// ============================================================

struct Cover
{
    std::string file;      // file name
    std::string book;      // book ID (Gutenberg) or file name (synthetic)
    std::string split;     // "train" or "test"
    std::string text;
    std::size_t eligible = 0;
};

// One payload configuration, for example "random_128".
struct PayloadConfig
{
    std::string name;
    std::string type;          // "plain", "random" or "frame"
    std::size_t bytes = 0;     // 0 = fill the cover to capacity
};

struct Sample
{
    std::string coverFile;
    std::string book;
    std::string split;
    std::string config;        // "clean" for unmodified covers
    int label = 0;             // 1 = encoded
    std::uint64_t seed = 0;
    std::size_t payloadBytes = 0;
    std::size_t changedLetters = 0;
    std::size_t totalCharacters = 0;
    std::size_t eligible = 0;
    det::FeatureVector features{};
    double score = 0.0;
};


// ============================================================
// SMALL HELPERS
// ============================================================

// Reads a simple CSV line (fields may be in double quotes).
std::vector<std::string> parseCsvLine(const std::string& line)
{
    std::vector<std::string> fields;
    std::string current;
    bool quoted = false;

    for (std::size_t i = 0; i < line.size(); ++i)
    {
        const char c = line[i];

        if (quoted)
        {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') { current += '"'; ++i; }
            else if (c == '"') { quoted = false; }
            else { current += c; }
        }
        else if (c == '"') { quoted = true; }
        else if (c == ',') { fields.push_back(current); current.clear(); }
        else if (c != '\r') { current += c; }
    }

    fields.push_back(current);
    return fields;
}

std::string csvField(const std::string& value)
{
    if (value.find_first_of(",\"\n") == std::string::npos)
    {
        return value;
    }

    std::string out = "\"";
    for (char c : value) { out += (c == '"') ? std::string("\"\"") : std::string(1, c); }
    return out + "\"";
}

std::size_t countChanged(const std::string& a, const std::string& b)
{
    std::size_t changed = 0;
    for (std::size_t i = 0; i < a.size(); ++i) { changed += (a[i] != b[i]) ? 1 : 0; }
    return changed;
}


// ============================================================
// LOADING COVERS
// ============================================================

std::vector<Cover> loadGutenberg(const fs::path& project)
{
    const fs::path manifest = project / "dataset" / "gutenberg-manifest.csv";
    std::ifstream in(manifest);

    if (!in)
    {
        throw std::runtime_error("Cannot open " + manifest.string() + " (run tools/build_gutenberg_dataset.py).");
    }

    std::string line;
    std::getline(in, line);
    const std::vector<std::string> header = parseCsvLine(line);

    auto column = [&header](const std::string& name)
    {
        const auto found = std::find(header.begin(), header.end(), name);
        if (found == header.end()) { throw std::runtime_error("manifest has no column " + name); }
        return static_cast<std::size_t>(found - header.begin());
    };

    const std::size_t fileColumn = column("cover_file");
    const std::size_t bookColumn = column("book_id");
    const std::size_t splitColumn = column("split");

    std::vector<Cover> covers;

    while (std::getline(in, line))
    {
        if (line.empty()) { continue; }

        const std::vector<std::string> fields = parseCsvLine(line);
        Cover cover;
        cover.file = fields[fileColumn];
        cover.book = fields[bookColumn];
        cover.split = fields[splitColumn];
        cover.text = cdp::readTextFile(project / "dataset" / "gutenberg-covers" / cover.file);
        cover.eligible = cdp::findEligiblePositions(cover.text).size();
        covers.push_back(cover);
    }

    return covers;
}

// Synthetic covers have no books; every 4th file (sorted by name) is TEST.
std::vector<Cover> loadSynthetic(const fs::path& project)
{
    std::vector<fs::path> files;

    for (const auto& entry : fs::directory_iterator(project / "dataset" / "synthetic-covers"))
    {
        if (entry.path().extension() == ".txt") { files.push_back(entry.path()); }
    }

    std::sort(files.begin(), files.end());

    std::vector<Cover> covers;

    for (std::size_t i = 0; i < files.size(); ++i)
    {
        Cover cover;
        cover.file = files[i].filename().string();
        cover.book = cover.file;
        cover.split = (i % 4 == 3) ? "test" : "train";
        cover.text = cdp::readTextFile(files[i]);
        cover.eligible = cdp::findEligiblePositions(cover.text).size();
        covers.push_back(cover);
    }

    return covers;
}


// ============================================================
// PAYLOADS
// ============================================================

// Ordinary English-like text, used as a plaintext payload.
std::string makePlaintext(std::size_t bytes, std::mt19937_64& rng)
{
    static const std::vector<std::string> words =
    {
        "the", "meeting", "will", "move", "to", "the", "north", "gate", "at", "dawn",
        "bring", "the", "documents", "and", "wait", "for", "my", "signal", "before",
        "you", "speak", "with", "anyone", "about", "the", "plan", "we", "agreed",
        "on", "last", "week", "keep", "this", "message", "private", "and", "safe",
        "please", "confirm", "that", "you", "received", "the", "package", "today"
    };

    std::string text;

    while (text.size() < bytes)
    {
        if (!text.empty()) { text += ' '; }
        text += words[static_cast<std::size_t>(cdp::uniformBelow(rng, words.size()))];
    }

    text.resize(bytes);
    return text;
}

// Random bytes stand in for encrypted data, which looks random.
std::string makeRandomBytes(std::size_t bytes, std::mt19937_64& rng)
{
    std::string data(bytes, '\0');
    for (char& c : data) { c = static_cast<char>(rng() & 0xFF); }
    return data;
}

std::vector<PayloadConfig> payloadConfigs()
{
    std::vector<PayloadConfig> configs;

    for (const char* type : { "plain", "random" })
    {
        for (std::size_t bytes : { 16, 32, 64, 128, 256, 500 })
        {
            configs.push_back({ std::string(type) + "_" + std::to_string(bytes), type, bytes });
        }

        configs.push_back({ std::string(type) + "_max", type, 0 });
    }

    // Exactly the Phase 4 shape: 640 random bytes, no length header.
    configs.push_back({ "frame_640", "frame", 640 });

    return configs;
}

// Encodes one payload into a cover. Returns false if the cover is too small.
bool encodeSample(
    const Cover& cover,
    const PayloadConfig& config,
    std::mt19937_64& rng,
    Sample& sample,
    std::string& encoded
)
{
    const std::size_t capacityBytes = cover.eligible >= 32 ? (cover.eligible - 32) / 8 : 0;
    sample.seed = rng();

    if (config.type == "frame")
    {
        const std::size_t bits = config.bytes * 8;
        if (bits > cover.eligible) { return false; }

        const std::string frame = makeRandomBytes(config.bytes, rng);
        std::vector<int> frameBits;
        frameBits.reserve(bits);

        for (unsigned char c : frame)
        {
            for (int bit = 7; bit >= 0; --bit) { frameBits.push_back((c >> bit) & 1); }
        }

        encoded = cdp::encodeBits(cover.text, frameBits, sample.seed);
        sample.payloadBytes = config.bytes;
        return true;
    }

    const std::size_t bytes = config.bytes == 0 ? capacityBytes : config.bytes;
    if (bytes == 0 || bytes > capacityBytes) { return false; }

    const std::string payload =
        config.type == "plain" ? makePlaintext(bytes, rng) : makeRandomBytes(bytes, rng);

    encoded = cdp::encodeMessage(cover.text, payload, sample.seed);
    sample.payloadBytes = bytes;
    return true;
}


// ============================================================
// VOCABULARY (LEAVE ONE BOOK OUT FOR TRAINING COVERS)
// ============================================================

struct VocabularyBuilder
{
    // word -> number of distinct TRAIN books that use it
    std::map<std::string, int> bookCount;
    // book -> its own words
    std::map<std::string, std::set<std::string>> wordsOfBook;

    void addTrainingCover(const Cover& cover)
    {
        for (const std::string& word : det::extractWords(cover.text))
        {
            if (wordsOfBook[cover.book].insert(word).second)
            {
                ++bookCount[word];
            }
        }
    }

    // All TRAIN words.
    det::Vocabulary full() const
    {
        det::Vocabulary vocabulary;
        for (const auto& [word, count] : bookCount) { vocabulary.insert(word); }
        return vocabulary;
    }

    // All TRAIN words that also appear in some OTHER book.
    det::Vocabulary withoutBook(const std::string& book) const
    {
        det::Vocabulary vocabulary;
        const auto own = wordsOfBook.find(book);

        for (const auto& [word, count] : bookCount)
        {
            const bool inOwnBook = own != wordsOfBook.end() && own->second.count(word) != 0;
            if (count - (inOwnBook ? 1 : 0) > 0) { vocabulary.insert(word); }
        }

        return vocabulary;
    }
};


// ============================================================
// EXPERIMENT
// ============================================================

// Sets excluded features to 0 for every sample. A feature that is
// always 0 has no spread, so the model gives it weight 0: the
// detector is trained and tested as if that feature did not exist.
void applyExclusions(det::FeatureVector& features, const std::vector<std::size_t>& excluded)
{
    for (std::size_t index : excluded)
    {
        features[index] = 0.0;
    }
}

int runExperiment(
    const fs::path& project,
    const std::string& dataset,
    const fs::path& outFolder,
    std::uint64_t seed,
    const std::vector<std::string>& excludedNames
)
{
    // Which features to leave out (ablation), by name.
    std::vector<std::size_t> excluded;

    for (const std::string& name : excludedNames)
    {
        const auto found = std::find(det::FEATURE_NAMES.begin(), det::FEATURE_NAMES.end(), name);

        if (found == det::FEATURE_NAMES.end())
        {
            throw std::invalid_argument("Unknown feature in --exclude: " + name);
        }

        excluded.push_back(static_cast<std::size_t>(found - det::FEATURE_NAMES.begin()));
    }

    const std::vector<Cover> covers =
        dataset == "gutenberg" ? loadGutenberg(project) : loadSynthetic(project);

    std::set<std::string> trainBooks, testBooks;
    for (const Cover& c : covers) { (c.split == "train" ? trainBooks : testBooks).insert(c.book); }

    for (const std::string& book : trainBooks)
    {
        if (testBooks.count(book) != 0)
        {
            throw std::runtime_error("Book " + book + " is in both TRAIN and TEST.");
        }
    }

    if (!excludedNames.empty())
    {
        std::cout << "ABLATION: features left out:";
        for (const std::string& name : excludedNames) { std::cout << " " << name; }
        std::cout << "\n";
    }

    std::cout << "Dataset: " << dataset << ", " << covers.size() << " covers, "
              << trainBooks.size() << " train / " << testBooks.size() << " test books\n";

    // Vocabulary from clean TRAIN covers.
    VocabularyBuilder builder;
    for (const Cover& c : covers) { if (c.split == "train") { builder.addTrainingCover(c); } }

    const det::Vocabulary fullVocabulary = builder.full();
    std::map<std::string, det::Vocabulary> trainVocabulary;
    for (const std::string& book : trainBooks) { trainVocabulary[book] = builder.withoutBook(book); }

    std::cout << "Vocabulary: " << fullVocabulary.size() << " words\n";

    // Build samples.
    const std::vector<PayloadConfig> configs = payloadConfigs();
    std::mt19937_64 rng(seed);
    std::vector<Sample> samples;
    std::map<std::string, std::size_t> skippedTooSmall;

    for (const Cover& cover : covers)
    {
        const det::Vocabulary& vocabulary =
            cover.split == "train" ? trainVocabulary[cover.book] : fullVocabulary;

        Sample clean;
        clean.coverFile = cover.file;
        clean.book = cover.book;
        clean.split = cover.split;
        clean.config = "clean";
        clean.totalCharacters = cover.text.size();
        clean.eligible = cover.eligible;
        clean.features = det::computeFeatures(cover.text, vocabulary);
        applyExclusions(clean.features, excluded);
        samples.push_back(clean);

        // TRAIN: one encoding per configuration. TEST: three.
        const int repeats = cover.split == "train" ? 1 : 3;

        for (const PayloadConfig& config : configs)
        {
            for (int r = 0; r < repeats; ++r)
            {
                Sample s = clean;
                s.config = config.name;
                s.label = 1;
                std::string encoded;

                if (!encodeSample(cover, config, rng, s, encoded))
                {
                    ++skippedTooSmall[config.name];
                    continue;
                }

                s.changedLetters = countChanged(cover.text, encoded);
                s.features = det::computeFeatures(encoded, vocabulary);
                applyExclusions(s.features, excluded);
                samples.push_back(s);
            }
        }
    }

    // Train on TRAIN samples.
    std::vector<det::FeatureVector> trainFeatures;
    std::vector<int> trainLabels;

    for (const Sample& s : samples)
    {
        if (s.split == "train") { trainFeatures.push_back(s.features); trainLabels.push_back(s.label); }
    }

    det::Model model = det::train(trainFeatures, trainLabels);

    std::vector<double> trainClean;
    for (Sample& s : samples)
    {
        s.score = det::score(model, s.features);
        if (s.split == "train" && s.label == 0) { trainClean.push_back(s.score); }
    }

    model.threshold = det::thresholdForFalsePositiveRate(trainClean, 0.01);

    // Metrics on TEST, per configuration and for all configurations together.
    fs::create_directories(outFolder);
    // Ablation runs get their own file names, e.g.
    // phase3_gutenberg_without_q_not_u_rate_swap_fix_rate_metrics.csv
    std::string prefix = "phase3_" + dataset;

    if (!excludedNames.empty())
    {
        prefix += "_without";
        for (const std::string& name : excludedNames) { prefix += "_" + name; }
    }

    std::vector<double> testClean;
    std::size_t falsePositives = 0;
    for (const Sample& s : samples)
    {
        if (s.split == "test" && s.label == 0)
        {
            testClean.push_back(s.score);
            falsePositives += (s.score > model.threshold) ? 1 : 0;
        }
    }

    const double fpr = testClean.empty() ? 0.0 : static_cast<double>(falsePositives) / testClean.size();
    const auto fprCi = det::wilsonInterval(falsePositives, testClean.size());

    std::ofstream metrics(outFolder / (prefix + "_metrics.csv"));
    metrics << std::fixed << std::setprecision(6);
    metrics << "dataset,config,test_clean,test_encoded,false_positives,false_positive_rate,fpr_ci_low,fpr_ci_high,"
               "detected,detection_rate,tpr_ci_low,tpr_ci_high,balanced_accuracy,roc_auc,"
               "mean_payload_bytes,mean_changed_letters,changed_percent_of_characters,changed_percent_of_eligible,"
               "skipped_cover_too_small\n";

    std::vector<std::string> configNames;
    for (const PayloadConfig& c : configs) { configNames.push_back(c.name); }
    configNames.push_back("all_encoded");

    std::cout << "\nTEST results (threshold " << model.threshold << ", chosen for <= 1% false positives on TRAIN)\n";
    std::cout << "Clean test covers: " << testClean.size() << ", false positives: " << falsePositives
              << " (" << std::setprecision(1) << std::fixed << 100.0 * fpr << "%)\n\n";
    std::cout << std::left << std::setw(13) << "config" << std::right << std::setw(9) << "detect%"
              << std::setw(9) << "AUC" << std::setw(11) << "bal.acc%" << std::setw(12) << "changed%\n";

    for (const std::string& name : configNames)
    {
        std::vector<double> encodedScores;
        std::size_t detected = 0;
        double payload = 0.0, changed = 0.0, percentChars = 0.0, percentEligible = 0.0;

        for (const Sample& s : samples)
        {
            if (s.split != "test" || s.label != 1) { continue; }
            if (name != "all_encoded" && s.config != name) { continue; }

            encodedScores.push_back(s.score);
            detected += (s.score > model.threshold) ? 1 : 0;
            payload += static_cast<double>(s.payloadBytes);
            changed += static_cast<double>(s.changedLetters);
            percentChars += 100.0 * s.changedLetters / static_cast<double>(s.totalCharacters);
            percentEligible += 100.0 * s.changedLetters / static_cast<double>(s.eligible);
        }

        const std::size_t n = encodedScores.size();
        const double nn = n ? static_cast<double>(n) : 1.0;
        const double tpr = static_cast<double>(detected) / nn;
        const auto tprCi = det::wilsonInterval(detected, n);
        const double balanced = 0.5 * (tpr + (1.0 - fpr));
        const double auc = det::rocAuc(testClean, encodedScores);

        metrics << dataset << "," << name << "," << testClean.size() << "," << n << ","
                << falsePositives << "," << fpr << "," << fprCi[0] << "," << fprCi[1] << ","
                << detected << "," << tpr << "," << tprCi[0] << "," << tprCi[1] << ","
                << balanced << "," << auc << ","
                << payload / nn << "," << changed / nn << "," << percentChars / nn << "," << percentEligible / nn << ","
                << (name == "all_encoded" ? 0 : skippedTooSmall[name]) << "\n";

        std::cout << std::left << std::setw(13) << name << std::right << std::fixed
                  << std::setw(8) << std::setprecision(1) << 100.0 * tpr << "%"
                  << std::setw(9) << std::setprecision(3) << auc
                  << std::setw(10) << std::setprecision(1) << 100.0 * balanced << "%"
                  << std::setw(10) << std::setprecision(3) << percentChars / nn << "%\n";
    }

    // Per-sample scores (TEST only) and the model.
    std::ofstream sampleFile(outFolder / (prefix + "_test_samples.csv"));
    sampleFile << std::setprecision(10);
    sampleFile << "cover_file,book,config,label,seed,payload_bytes,changed_letters,score,flagged";
    for (const char* f : det::FEATURE_NAMES) { sampleFile << "," << f; }
    sampleFile << "\n";

    for (const Sample& s : samples)
    {
        if (s.split != "test") { continue; }

        sampleFile << csvField(s.coverFile) << "," << csvField(s.book) << "," << s.config << "," << s.label << ","
                   << s.seed << "," << s.payloadBytes << "," << s.changedLetters << "," << s.score << ","
                   << (s.score > model.threshold ? 1 : 0);
        for (double f : s.features) { sampleFile << "," << f; }
        sampleFile << "\n";
    }

    std::ofstream modelFile(outFolder / (prefix + "_model.txt"));
    modelFile << det::modelToText(model);

    std::cout << "\nFeature weights (standardized):\n";
    for (std::size_t i = 0; i < det::FEATURE_COUNT; ++i)
    {
        std::cout << "  " << std::left << std::setw(18) << det::FEATURE_NAMES[i]
                  << std::right << std::setprecision(3) << std::setw(9) << model.weight[i] << "\n";
    }

    std::cout << "\nWrote " << (outFolder / (prefix + "_metrics.csv")).string() << "\n";
    return 0;
}


// ============================================================
// SCORE ONE FILE
// ============================================================

int scoreFile(const fs::path& file, const fs::path& modelPath, const fs::path& project)
{
    const det::Model model = det::modelFromText(cdp::readTextFile(modelPath));

    // Vocabulary: all clean TRAIN Gutenberg covers.
    VocabularyBuilder builder;
    for (const Cover& c : loadGutenberg(project)) { if (c.split == "train") { builder.addTrainingCover(c); } }

    const det::FeatureVector f = det::computeFeatures(cdp::readTextFile(file), builder.full());
    const double s = det::score(model, f);

    std::cout << std::setprecision(6) << "score " << s << " (threshold " << model.threshold << "): "
              << (s > model.threshold ? "LOOKS CDP-ENCODED" : "looks clean") << "\n";

    for (std::size_t i = 0; i < det::FEATURE_COUNT; ++i)
    {
        std::cout << "  " << det::FEATURE_NAMES[i] << " = " << f[i] << "\n";
    }

    return 0;
}


// ============================================================
// MAIN
// ============================================================

void printHelp()
{
    std::cout
        << "CDP-Detector v0.1: Phase 3 steganalysis\n"
        << "\n"
        << "Run the experiment:\n"
        << "  --dataset gutenberg|synthetic   which covers (default gutenberg)\n"
        << "  --project FOLDER                repository root (default .)\n"
        << "  --out FOLDER                    where result files go (default detector_results)\n"
        << "  --seed N                        experiment seed (default 31415)\n"
        << "  --exclude A,B                   leave features out (ablation), e.g. q_not_u_rate\n"
        << "\n"
        << "Score one file:\n"
        << "  --score FILE --model MODEL      e.g. --model results/phase3_gutenberg_model.txt\n";
}

int main(int argc, char* argv[])
{
    try
    {
        const cdp::cli::Options options =
            cdp::cli::parse(argc, argv, { "dataset", "project", "out", "seed", "score", "model", "exclude" });

        if (options.help)
        {
            printHelp();
            return 0;
        }

        const fs::path project = cdp::cli::getString(options, "project", ".");

        if (cdp::cli::has(options, "score"))
        {
            return scoreFile(
                cdp::cli::getString(options, "score", ""),
                cdp::cli::getString(options, "model", "results/phase3_gutenberg_model.txt"),
                project
            );
        }

        const std::string dataset = cdp::cli::getString(options, "dataset", "gutenberg");

        if (dataset != "gutenberg" && dataset != "synthetic")
        {
            throw std::invalid_argument("--dataset must be gutenberg or synthetic.");
        }

        return runExperiment(
            project,
            dataset,
            cdp::cli::getString(options, "out", "detector_results"),
            cdp::cli::getUint64(options, "seed", 31415),
            cdp::cli::has(options, "exclude")
                ? cdp::cli::splitList(cdp::cli::getString(options, "exclude", ""), ',')
                : std::vector<std::string>()
        );
    }
    catch (const std::exception& error)
    {
        std::cerr << "\nERROR:\n" << error.what() << "\n";
        return 1;
    }
}
