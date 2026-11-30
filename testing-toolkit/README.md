CDP Testing & Detection Toolkit

Overview

This folder contains the Phase 2 testing toolkit for the Celestial-Dyslexic Protocol (CDP) experiment.

Phase 1 focused on proving that the basic CDP encode/decode process could work. Phase 2 focuses on measuring how the implementation behaves across many different test conditions and creating data that can later be used for steganalysis and detector development.

The toolkit is an experimental research tool. A successful test means the implementation behaved as expected under the tested conditions. It does not prove cryptographic security, secrecy, or undetectability.

What the Toolkit Tests

The toolkit automatically varies:

cover text

hidden message

payload length

message number

UTC date and time

planet pair

calculated planetary distances

derived celestial seed

Each experiment performs three main validation checks:

Correct-seed recovery
The encoded message is decoded using the correct seed and compared with the original hidden message.

Deterministic repeatability
The same experiment is encoded again in the same run to verify that identical inputs produce identical output.

Near-miss wrong-seed negative controls
Five seeds that are almost right are tried: messageNum +1 and -1, the date +1 and -1 second, and the two planets swapped. For each, the toolkit records whether it collided with the real seed, the bit-error rate of the message bits (expected near 50%), and whether decoding rejected the header, returned a wrong message, or recovered the original. The check passes when no non-colliding near miss recovers the message.

An experiment that throws an error (for example because its cover is too small) is recorded as a status=ERROR row with the error message, and the session continues. The exit code is 1 if any experiment errored or failed a check.

Dataset

The preferred repository layout is:

dataset/
└── synthetic-covers/
    └── 100 synthetic cover .txt files

For backward compatibility, the toolkit also accepts the older local layout:

covers/
└── 100 synthetic cover .txt files

The toolkit recursively discovers every .txt file in the selected cover folder.

At least 100 cover files are required.

The current dataset is synthetic. It is useful for controlled implementation testing, but it should not be treated as evidence of performance on natural human writing.

Required Runtime Files

The folder you provide to the toolkit must also contain:

kernels/
├── naif0012.tls
└── de440.bsp

These files are used by NASA/JPL CSPICE for the astronomical calculations.

The main repository includes setup scripts that download the required CSPICE package and kernel files.

Building in Visual Studio

Current development environment:

Windows

Visual Studio

x64 build target

C++20

NASA/JPL CSPICE

The toolkit is the CDP-Toolkit project (testing-toolkit/CDP-Toolkit.vcxproj) in the main solution. It is built from:

testing-toolkit/Main.cpp (experiment runner, statistics, CSV output)

cdp_core.h / cdp_core.cpp in the repository root (the shared CDP algorithm, also used by the Phase 1 program)

To build it:

Run setup_dependencies.bat once from the repository root.

Open CDP-Experiment.slnx in Visual Studio.

Select the x64 platform and build the solution.

Right-click CDP-Toolkit and choose Set as Startup Project to run it.

When run from Visual Studio, the working directory is the repository root, so you can enter . at the folder prompt.

The CSPICE folders are intentionally not committed to Git and should be created by the repository setup script.

Running the Toolkit

From the repository root, the toolkit can be run with command-line options:

CDP-Toolkit.exe --project . --runs 5 --seed 2672600482584227309

--project FOLDER   CDP folder with dataset/synthetic-covers and kernels/ (default .)
--runs N           runs per cover, 1-20 (default 5)
--seed N           master random seed; 0 = new random session (default 0)
--out FOLDER       where session folders go (default <project>/toolkit_results)
--help             list the options

The command above reproduces the published Phase 2 v2 session (results/phase2_v2_*).

Run it with no options to be asked for each setting instead. Enter the root folder of the CDP repository or working project when prompted.

Example:

C:\path\to\Celestial-dyslexic-protocol-experiment

The toolkit expects that folder to contain:

dataset/synthetic-covers/
kernels/naif0012.tls
kernels/de440.bsp

If dataset/synthetic-covers/ is not present, it will also check the legacy:

covers/

location.

The toolkit then asks for:

Runs per cover [default 5, range 1-20]

and:

Master random seed [0 = create a new random session]

Entering 0 creates a new random session.

Entering a previously recorded master seed reproduces the same randomized test sequence. Since algorithm v2 the toolkit uses only its own portable random draws, so the sequence is designed to be the same on every compiler; it also depends on the pinned CSPICE version and kernel files.

Output

Each run creates a new timestamped folder under:

toolkit_results/

Example:

toolkit_results/
└── session_YYYYMMDD_HHMMSS_<seed>/
    ├── experiments.csv
    ├── covers.csv
    ├── session_summary.txt
    ├── messages/
    └── encoded/

experiments.csv

Contains one row per experiment, including:

cover file

inferred category

message length

payload bits

message number

UTC time

planet pair

planetary distances (17 significant digits) and the same distances rounded to whole km

celestial seed

cover size

eligible positions

capacity use

changed characters

changed words

b → d

d → b

p → q

q → p

original and encoded letter counts

balance metrics

eligible-character entropy

correct-seed result

deterministic-repeat result

wrong-seed result

for each of the five near misses (nm_msgnum_plus1, nm_msgnum_minus1, nm_time_plus1s, nm_time_minus1s, nm_planets_swapped): seed, collision, bit-error rate, decode outcome

runtime

generated message filename

encoded filename

status (OK or ERROR) and error message

covers.csv

Contains baseline statistics for the discovered cover files.

session_summary.txt

Contains the high-level results for the full test session.

messages/

Contains the generated hidden messages used in the experiments.

encoded/

Contains the generated encoded cover texts.

The entire toolkit_results/ folder is ignored by Git because the outputs can be regenerated.

Verified 500-Experiment Run

The first major Phase 2 run used:

Cover files tested:                  100
Runs per cover:                        5
Total experiments:                   500

Correct-seed decode passes:      500 / 500
Deterministic repeat passes:     500 / 500
Wrong-seed rejection passes:     500 / 500

Mean cover modification:          2.204685%
Median cover modification:        2.176294%
Mean eligible-position change:   27.978514%
Mean capacity utilization:       55.948578%
Mean changed words:            1404.080000
Mean runtime per experiment:      12.305642 ms

A second 500-experiment verification run was also completed successfully after updating the toolkit to support the GitHub dataset path.

The public repository keeps the first 500-run research dataset (algorithm v1) and the algorithm v2 rerun, which also includes the near-miss controls:

results/
├── phase2_500_experiments.csv   (v1)
├── phase2_500_summary.txt
├── phase2_v2_experiments.csv    (v2)
└── phase2_v2_summary.txt

See "Algorithm Versions" and "500-Experiment Results" in the main README for the comparison.

Current Limitations

Synthetic Cover Text

The current 100-cover dataset is synthetic. Future research should include naturally written control samples.

Visible Word Corruption

Because the current CDP implementation directly substitutes:

b ↔ d
p ↔ q

it can produce malformed words.

That may make the current method detectable through relatively simple linguistic or statistical analysis.

Public Celestial Inputs

Planetary positions are public information.

The celestial seed is therefore treated as a deterministic experimental input, not as a secret cryptographic key.

No Payload Encryption Yet

The current toolkit tests steganographic placement and recovery.

The hidden payload is not yet protected by a standard authenticated-encryption layer.

Planned Detection Work

The next research stage is to build CDP Detector v0.1.

Initial detector features may include:

b/d balance

p/q balance

unusual q frequency

eligible-character entropy

substitution-pattern frequency

malformed-word rate

misspelling rate

comparison of original and encoded character distributions

The detector should eventually be evaluated using both encoded samples and naturally written control texts so false-positive and false-negative rates can be measured.

Planned Security Layer

A future version may add established authenticated encryption before CDP embedding.

A possible architecture is:

plaintext
    ↓
authenticated encryption
    ↓
ciphertext
    ↓
CDP embedding
    ↓
carrier text

The intended separation of responsibilities is:

Encryption
= protects the contents of the message

CDP
= experiments with concealing or obscuring where the payload is carried

The project should use established cryptography rather than a custom encryption algorithm.

A future implementation could evaluate a standard authenticated-encryption mode such as AES-256-GCM. Key exchange or post-quantum key establishment can be studied separately after the authenticated-encryption layer is working correctly.

This planned encryption work is not yet implemented and should not be described as a current security property of CDP.

Research Goal

The main Phase 2 question is no longer only whether the program can hide and recover a message.

The larger question is:

Can linguistic steganography based on intentionally introduced character substitutions be reliably distinguished from normal English text using statistical and linguistic analysis while maintaining an acceptably low false-positive rate?

The testing toolkit is intended to provide the data needed to investigate that question.
