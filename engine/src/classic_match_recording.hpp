#pragma once

#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "classic_recording_revision.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace captain {

// Each recording gets a new directory. Publish a checkpoint only after the write succeeds.
class ClassicMatchRecording {
public:
    ClassicMatchRecording(const std::filesystem::path& directory, const MatchRuntimeState& state,
                          const MatchContentIdentity& identity)
        : directory_(directory), identity_(identity) {
        if (!std::filesystem::create_directory(directory_))
            throw std::invalid_argument("Choose a new recording directory");

        write_new_file(classic_recording_rules_file, [](const auto& path) {
            std::ofstream output(path, std::ios::binary);
            output << classic_recording_rules_magic << '\n' << classic_recording_rules_revision << '\n';
            output.close();
            if (!output) throw std::runtime_error("Cannot write Classic recording rules");
        });

        inputs_.open(directory_ / "inputs.tsv", std::ios::binary);
        if (!inputs_) throw std::runtime_error("Cannot create match input log");
        inputs_ << "sequence\theld\tpressed\tphase\tclock\towner" << std::endl;
        if (!inputs_) throw std::runtime_error("Cannot write match input log header");
        save("start.cmjmatch", state);
    }

    void accepted(ClientButtonSample sample, const MatchRuntimeState& state) {
        inputs_ << state.last_sequence << '\t' << unsigned(sample.held) << '\t'
                << unsigned(sample.pressed) << '\t' << unsigned(state.session.phase) << '\t'
                << state.session.current.clock.remaining << '\t'
                << unsigned(state.session.current.field.ball_owner) << std::endl;
        if (!inputs_) throw std::runtime_error("Cannot write match input log");
    }

    void stopped(ClientButtonSample sample, const MatchRuntimeState& state, std::string_view reason) const {
        write_new_file("stop.txt", [&](const auto& path) {
            std::ofstream output(path, std::ios::binary);
            output << "Last accepted sequence " << state.last_sequence << '\n'
                   << "Held " << unsigned(sample.held) << " pressed " << unsigned(sample.pressed) << '\n'
                   << reason << '\n';
            output.close();
            if (!output) throw std::runtime_error("Cannot record match stop");
        });
    }

    void save(const std::string& name, const MatchRuntimeState& state) const {
        write_new_file(name, [&](const auto& path) {
            std::ofstream file(path, std::ios::binary);
            if (!file) throw std::runtime_error("Cannot create match checkpoint");
            write_match_save(file, state, identity_);
            file.close();
            if (!file) throw std::runtime_error("Cannot finish match checkpoint");
        });
    }

    template<class Writer>
    void write_new_file(const std::string& name, Writer write) const {
        namespace fs = std::filesystem;
        const auto target = directory_ / name;
        const auto staging = directory_ / (name + ".tmp");
        // Claim the staging path before touching its contents, including on a retry.
        if (!fs::create_directory(staging)) throw std::runtime_error("Recording staging directory already exists");
        const auto data = staging / "data";
        std::error_code ignored;
        try {
            if (fs::exists(fs::symlink_status(target))) throw std::runtime_error("Recording file already exists: " + name);
            write(data);
            fs::rename(data, target);
        } catch (...) {
            fs::remove(data, ignored);
            fs::remove(staging, ignored);
            throw;
        }
        fs::remove(staging, ignored);
    }

private:
    std::filesystem::path directory_;
    MatchContentIdentity identity_;
    std::ofstream inputs_;
};

}  // namespace captain
