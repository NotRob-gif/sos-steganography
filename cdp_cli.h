// ============================================================
// CDP CLI - A SMALL COMMAND-LINE ARGUMENT PARSER
// ============================================================
//
// Lets Main.cpp and the toolkit take options like:
//
//   CDP-Experiment.exe --message-num 5 --date "2026 SEP 12 12:00:00 UTC"
//   CDP-Toolkit.exe --project . --runs 5 --seed 2672600482584227309
//
// Supported forms:
//
//   --name value
//   --name=value
//   --help   (or -h)
//
// Unknown options and badly formed numbers are reported as
// errors (std::invalid_argument), so a typo never silently
// falls back to a default.
//
// Everything is in this header ("header-only"), so any program
// can use it by including the file. It does not need CSPICE,
// which lets CDP-Tests check it on every platform.
//

#pragma once

#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace cdp
{
namespace cli
{
    struct Options
    {
        // Option name (without "--") -> value.
        std::map<std::string, std::string> values;

        // True if --help or -h was given.
        bool help = false;
    };


    // Parse the command line.
    //
    // argv[0] is the program name and is skipped.
    // allowedNames lists every option the program understands
    // (without "--").
    inline Options parse(
        int argc,
        const char* const argv[],
        const std::vector<std::string>& allowedNames
    )
    {
        Options options;

        for (int i = 1; i < argc; ++i)
        {
            const std::string argument = argv[i];

            if (argument == "--help" || argument == "-h")
            {
                options.help = true;
                continue;
            }

            if (argument.size() < 3 || argument.compare(0, 2, "--") != 0)
            {
                throw std::invalid_argument(
                    "Unexpected argument \"" + argument +
                    "\". Options start with --. Use --help to list them."
                );
            }

            std::string name = argument.substr(2);
            std::string value;
            bool haveValue = false;

            // --name=value form
            const std::size_t equals = name.find('=');

            if (equals != std::string::npos)
            {
                value = name.substr(equals + 1);
                name = name.substr(0, equals);
                haveValue = true;
            }

            bool known = false;

            for (const std::string& allowed : allowedNames)
            {
                if (allowed == name)
                {
                    known = true;
                }
            }

            if (!known)
            {
                throw std::invalid_argument(
                    "Unknown option --" + name + ". Use --help to list the options."
                );
            }

            // --name value form: the value is the next argument.
            if (!haveValue)
            {
                if (i + 1 >= argc)
                {
                    throw std::invalid_argument(
                        "Option --" + name + " needs a value."
                    );
                }

                value = argv[++i];
            }

            if (options.values.count(name) != 0)
            {
                throw std::invalid_argument(
                    "Option --" + name + " was given more than once."
                );
            }

            options.values[name] = value;
        }

        return options;
    }


    // True if the option was given.
    inline bool has(const Options& options, const std::string& name)
    {
        return options.values.count(name) != 0;
    }


    // The option's text value, or defaultValue if not given.
    inline std::string getString(
        const Options& options,
        const std::string& name,
        const std::string& defaultValue
    )
    {
        const auto found = options.values.find(name);

        return found == options.values.end() ? defaultValue : found->second;
    }


    // Parse a whole, non-negative number that fits in 64 bits.
    // Only digits are accepted: no sign, no spaces, no decimals.
    inline std::uint64_t parseUint64(
        const std::string& text,
        const std::string& optionName
    )
    {
        if (text.empty() || text.size() > 20)
        {
            throw std::invalid_argument(
                "Option --" + optionName + " needs a whole number, got \"" + text + "\"."
            );
        }

        std::uint64_t value = 0;

        for (char c : text)
        {
            if (c < '0' || c > '9')
            {
                throw std::invalid_argument(
                    "Option --" + optionName + " needs a whole number, got \"" + text + "\"."
                );
            }

            const std::uint64_t digit = static_cast<std::uint64_t>(c - '0');

            // Would value * 10 + digit go past the largest uint64?
            if (value > (UINT64_MAX - digit) / 10)
            {
                throw std::invalid_argument(
                    "Option --" + optionName + " is too large: \"" + text + "\"."
                );
            }

            value = value * 10 + digit;
        }

        return value;
    }


    // The option as a number, or defaultValue if not given.
    inline std::uint64_t getUint64(
        const Options& options,
        const std::string& name,
        std::uint64_t defaultValue
    )
    {
        const auto found = options.values.find(name);

        if (found == options.values.end())
        {
            return defaultValue;
        }

        return parseUint64(found->second, name);
    }


    // Split "A, B" at a separator and trim spaces around each part.
    // Empty parts are kept, so callers can reject them.
    inline std::vector<std::string> splitList(
        const std::string& text,
        char separator
    )
    {
        std::vector<std::string> parts;
        std::string current;

        auto trimAndAdd = [&parts](const std::string& part)
        {
            const std::size_t first = part.find_first_not_of(" \t");
            const std::size_t last = part.find_last_not_of(" \t");

            parts.push_back(
                first == std::string::npos
                ? std::string()
                : part.substr(first, last - first + 1)
            );
        };

        for (char c : text)
        {
            if (c == separator)
            {
                trimAndAdd(current);
                current.clear();
            }
            else
            {
                current += c;
            }
        }

        trimAndAdd(current);

        return parts;
    }
}
}
