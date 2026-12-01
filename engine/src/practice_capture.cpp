#include "captain/practice_capture.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace captain {
namespace {
constexpr auto create_error="Cannot create practice input log. Use a new file path.";
constexpr auto write_error="Cannot write practice input log";
constexpr auto restore_error="Cannot restore practice input log after a failed write";
constexpr std::string_view save_prefix="practice-";
constexpr std::string_view save_extension=".cmjpractice";

std::filesystem::path pending_save_marker(std::filesystem::path path) {
 path+=".pending";
 return path;
}

bool matches_save_mode(const std::filesystem::path& path,bool series,PracticeControllers controllers) {
 std::ifstream input(path,std::ios::binary);
 if(input) {
  try {
   const auto replay=replay_practice(input,0);
   return replay.run.series.has_value()==series && replay.run.match.controllers()==controllers;
  } catch(const std::invalid_argument&) {
  } catch(const std::runtime_error&) {
  }
 }
 return false;
}

std::string make_header(const PracticeRun& run) {
 std::ostringstream output;
 write_practice_replay_header(output,run);
 return output.str();
}
}

std::optional<std::filesystem::path> latest_practice_save(const std::filesystem::path& directory,bool series,
                                                         PracticeControllers controllers) {
 namespace fs=std::filesystem;
 if(!fs::exists(directory))return std::nullopt;
 std::optional<fs::path> newest;
 fs::file_time_type latest{};
 for(const auto& entry:fs::directory_iterator(directory)) {
  const auto& path=entry.path();
  if(path.extension()!=save_extension || path.filename().u8string().compare(0,save_prefix.size(),save_prefix)!=0)
   continue;
  std::error_code error;
  if(!fs::is_regular_file(entry.symlink_status(error)) || error || entry.file_size(error)==0 || error)continue;
  const auto timestamp=entry.last_write_time(error);
  if(error || (newest && (timestamp<latest || (timestamp==latest && path<=*newest))))continue;
  if(!fs::exists(pending_save_marker(path),error) && !error && matches_save_mode(path,series,controllers)) {
   newest=path;
   latest=timestamp;
  }
 }
 return newest;
}

std::filesystem::path practice_save_folder(const std::filesystem::path& root,bool series,PracticeControllers controllers) {
 auto directory=root;
 if(controllers==PracticeControllers::versus)directory/="versus";
 if(series)directory/="series";
 return directory;
}

std::filesystem::path new_practice_save_path(const std::filesystem::path& directory) {
 std::filesystem::create_directories(directory);
 const auto timestamp=std::chrono::duration_cast<std::chrono::microseconds>(
     std::chrono::system_clock::now().time_since_epoch()).count();
 std::random_device random;
 return directory/(std::string(save_prefix)+std::to_string(timestamp)+"-"+std::to_string(random())+
                  "-"+std::to_string(random())+std::string(save_extension));
}

class PracticeCapture::File {
public:
#ifdef _WIN32
 explicit File(const std::filesystem::path& path)
  : handle_(CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr)) {
  if(handle_==INVALID_HANDLE_VALUE)throw std::runtime_error(create_error);
 }
 ~File() { CloseHandle(handle_); }

 void write(std::string_view data) {
  const auto size=data.size();
  while(!data.empty()) {
   const auto count=static_cast<DWORD>(std::min<std::size_t>(data.size(),1024*1024));
   DWORD written=0;
   if(!WriteFile(handle_,data.data(),count,&written,nullptr) || written!=count) {
    LARGE_INTEGER offset{};
    offset.QuadPart=committed_size_;
    if(!SetFilePointerEx(handle_,offset,nullptr,FILE_BEGIN) || !SetEndOfFile(handle_))
     throw std::runtime_error(restore_error);
    throw std::runtime_error(write_error);
   }
   data.remove_prefix(written);
  }
  committed_size_+=static_cast<LONGLONG>(size);
 }

private:
 HANDLE handle_;
 LONGLONG committed_size_=0;
#else
 explicit File(const std::filesystem::path& path)
  : descriptor_(::open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0666)) {
  if(descriptor_==-1)throw std::runtime_error(create_error);
 }
 ~File() { ::close(descriptor_); }

 void write(std::string_view data) {
  const auto size=data.size();
  while(!data.empty()) {
   const auto count=std::min<std::size_t>(data.size(),1024*1024);
   const auto written=::write(descriptor_,data.data(),count);
   if(written==-1 && errno==EINTR)continue;
   if(written!=static_cast<ssize_t>(count)) {
    if(::ftruncate(descriptor_,committed_size_)==-1 || ::lseek(descriptor_,committed_size_,SEEK_SET)==-1)
     throw std::runtime_error(restore_error);
    throw std::runtime_error(write_error);
   }
   data.remove_prefix(count);
  }
  committed_size_+=static_cast<off_t>(size);
 }

private:
 int descriptor_;
 off_t committed_size_=0;
#endif
};

PracticeCapture::PracticeCapture(const std::filesystem::path& path,const PracticeRun& run,PracticeCaptureMode mode)
 : PracticeCapture(path,make_header(run),mode) {}

PracticeCapture::PracticeCapture(const std::filesystem::path& path,std::string_view validated_prefix,PracticeCaptureMode mode)
 : mode_(mode) {
 if(mode_==PracticeCaptureMode::recording) {
  file_=std::make_unique<File>(path);
  file_->write(validated_prefix);
  return;
 }
 const auto marker=pending_save_marker(path);
 {
  // Keep the previous save discoverable until the entire new prefix is written.
  File pending(marker);
 }
 try {
  file_=std::make_unique<File>(path);
 } catch(...) {
  std::error_code ignored;
  std::filesystem::remove(marker,ignored);
  throw;
 }
 file_->write(validated_prefix);
 if(!std::filesystem::remove(marker))throw std::runtime_error("Cannot publish saved practice match");
}

PracticeCapture::~PracticeCapture()=default;

PracticeTickEvents PracticeCapture::tick(PracticeRun& run,ClientButtonSample home,ClientButtonSample away) {
 const auto phase=run.match.phase();
 if(mode_==PracticeCaptureMode::save && !home.pressed && (!run.match.local_versus() || !away.pressed) &&
    phase!=PracticePhase::open_play && phase!=PracticePhase::flight)
  return {};
 auto next=run;
 const auto events=next.tick(home,away);
 std::ostringstream row;
 write_practice_replay_tick(row,home,next,away);
 file_->write(row.str());
 run=std::move(next);
 return events;
}

}
