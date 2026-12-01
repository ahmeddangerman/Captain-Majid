#pragma once

#include "captain/practice_replay.hpp"
#include <filesystem>
#include <memory>

namespace captain {

struct PracticeContinuation {
 PracticeRun run;
 std::string prefix;
 std::uint64_t ticks=0;
};

enum class PracticeReplayTail { strict, confirmed_prefix };

// Return the exact bytes through the validated tick, keeping source line endings.
PracticeContinuation load_practice_continuation(std::istream&,std::optional<std::uint64_t> at_tick,
                                               PracticeReplayTail tail=PracticeReplayTail::strict,
                                               const PracticeReplayInputObserver& observe_inputs={});
PracticeContinuation read_practice_save(const std::filesystem::path&,bool series=false,
                                       PracticeControllers controllers=PracticeControllers::solo);
std::filesystem::path practice_save_folder(const std::filesystem::path& root,bool series,
                                         PracticeControllers controllers=PracticeControllers::solo);
std::optional<std::filesystem::path> latest_practice_save(const std::filesystem::path& directory,bool series=false,
                                                         PracticeControllers controllers=PracticeControllers::solo);
std::filesystem::path new_practice_save_path(const std::filesystem::path& directory);

enum class PracticeCaptureMode { recording, save };

class PracticeCapture {
public:
 PracticeCapture(const std::filesystem::path&,const PracticeRun&,PracticeCaptureMode=PracticeCaptureMode::recording);
 PracticeCapture(const std::filesystem::path&,std::string_view validated_prefix,
                 PracticeCaptureMode=PracticeCaptureMode::recording);
 ~PracticeCapture();

 // Commit a tick to the match after its recording has been written.
 PracticeTickEvents tick(PracticeRun&,ClientButtonSample home,ClientButtonSample away={});

private:
 class File;
 std::unique_ptr<File> file_;
 PracticeCaptureMode mode_;
};

}
