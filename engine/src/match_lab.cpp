#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "captain/restart_execution_provider.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/practice_capture.hpp"
#include "captain/practice_peer.hpp"
#include "captain/practice_replay.hpp"
#include "captain/practice_view.hpp"
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <locale>
#include <memory>
#include <sstream>
#include <string>
#include <stdexcept>
#include <tuple>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <shellapi.h>
#endif
namespace {
std::uint64_t parse_unsigned(const char* text,std::uint64_t max,const char* message){
 const std::string value(text);std::uint64_t result=0;const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result);
 if(value.empty() || parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size() || result>max)throw std::invalid_argument(message);
 return result;
}
unsigned parse_number(const char* text,unsigned max,const char* message){
 return static_cast<unsigned>(parse_unsigned(text,max,message));
}
std::filesystem::path argument_path(int index,char** argv) {
#ifdef _WIN32
 (void)argv;
 int wide_count=0;
 const auto release=[](wchar_t** arguments){LocalFree(arguments);};
 const std::unique_ptr<wchar_t*,decltype(release)> arguments(
  CommandLineToArgvW(GetCommandLineW(),&wide_count),release);
 if(!arguments || index>=wide_count)throw std::runtime_error("Cannot read command-line file path");
 return std::filesystem::path(arguments.get()[index]);
#else
 return std::filesystem::u8path(argv[index]);
#endif
}
captain::PracticeReplayObserver practice_timeline(std::ostream& out) {
 using namespace captain;
 using Marker=std::tuple<PracticePhase,PracticeNotice,unsigned,std::array<unsigned,2>,unsigned,unsigned,bool>;
 return [&out,previous=std::optional<Marker>{}](std::uint64_t tick,const PracticeMatch& match) mutable {
  const auto phase=match.phase();
  const unsigned target=match.choosing_pass() ? match.player_number(match.pass_recipient()) : 0;
  const bool shoot=phase==PracticePhase::action_menu && match.shoot_selected();
  const Marker current{phase,match.notice(),match.half(),match.score(),match.owner(),target,shoot};
  if(previous==current)return;
  const bool notice_changed=!previous || std::get<1>(*previous)!=match.notice();
  previous=current;
  const auto view=practice_view_text(match,PracticeLanguage::english);
  const auto narrow=[](std::wstring_view text) {
   std::string result;
   for(const auto character:text)result.push_back(character<=127 ? static_cast<char>(character) : '?');
   return result;
  };
  out<<"Tick "<<tick<<" | half "<<match.half()<<", "<<match.ticks_left()<<" ticks left | "
     <<match.score()[0]<<'-'<<match.score()[1]<<" | "<<narrow(view.heading);
  if(phase==PracticePhase::open_play)out<<" (player "<<match.player_number(match.owner())<<')';
  if(phase==PracticePhase::action_menu)out<<(shoot ? " (Shoot)" : " (Pass)");
  if(target)out<<" (player "<<target<<(match.pass_target_blocker() ? ", blocked)" : ")");
  if(notice_changed && !view.notice.empty())out<<" | "<<narrow(view.notice);
  out<<'\n';
 };
}
struct CommittedInput {
 std::uint64_t tick=0;
 std::array<captain::ClientButtonSample,2> players{};
};
using PracticeInputHistory=std::array<CommittedInput,captain::practice_recent_ticks>;

int serve_practice_replica(captain::PracticeReplay replay,PracticeInputHistory history,
                           const std::optional<std::filesystem::path>& output={},
                           std::string_view prefix={}) {
 if(!replay.run.match.local_versus())throw std::invalid_argument("A practice replica requires a Local Versus recording");
#ifdef _WIN32
 if(_setmode(_fileno(stdin),_O_BINARY)==-1)throw std::runtime_error("Cannot configure practice replica input");
#endif
 std::optional<captain::PracticeCapture> capture;
 if(output)capture.emplace(*output,prefix);
 const auto configuration=captain::practice_configuration(replay.run);
 const auto publish=[&](bool report) {
  std::cout<<"ok "<<replay.ticks<<' '
           <<(report ? captain::practice_peer_checkpoint(replay.run) : replay.run.checkpoint())<<std::endl;
 };
 std::array<std::optional<captain::ClientButtonSample>,2> pending;
 std::array<char,129> line{};
 constexpr auto maximum=std::numeric_limits<std::uint64_t>::max();
 for(;;) {
  std::cin.getline(line.data(),line.size());
  if(std::cin.bad())throw std::runtime_error("Cannot read practice replica command");
  if(std::cin.eof()) {
   if(std::cin.gcount())std::cout<<"error malformed"<<std::endl;
   return 0;
  }
  if(std::cin.fail()) {
   std::cin.clear();
   std::cin.ignore(std::numeric_limits<std::streamsize>::max(),'\n');
   std::cout<<"error malformed"<<std::endl;
   continue;
  }
  const std::string message(line.data(),static_cast<std::size_t>(std::cin.gcount()-1));
  if(message.find('\0')!=std::string::npos) {
   std::cout<<"error malformed"<<std::endl;
   continue;
  }
  std::istringstream request(message);
  std::string command,extra;
  request>>command;
  if(command=="state" || command=="full-state" || command=="configuration") {
   if(request>>extra)std::cout<<"error malformed"<<std::endl;
   else if(command!="configuration")publish(command=="full-state");
   else std::cout<<"configuration "<<configuration<<std::endl;
   continue;
  }
  if(command=="history") {
   try {
    std::string argument;
    if(!(request>>argument) || request>>extra)throw std::invalid_argument("Invalid history request");
    const auto number=parse_unsigned(argument.c_str(),maximum,"Invalid tick number");
    if(!number)throw std::invalid_argument("Invalid tick number");
    const auto& recorded=history[(number-1)%history.size()];
    if(recorded.tick!=number)std::cout<<"error history-unavailable"<<std::endl;
    else {
     std::cout<<"history "<<number;
     for(const auto& sample:recorded.players)
      std::cout<<' '<<static_cast<unsigned>(sample.held)<<' '<<static_cast<unsigned>(sample.pressed);
     std::cout<<std::endl;
    }
   } catch(const std::invalid_argument&) {
    std::cout<<"error malformed"<<std::endl;
   }
   continue;
  }
  const bool report=command=="input-report";
  const bool single_player=command=="input" || report;
  std::array<std::string,5> arguments;
  if((command!="step" && !single_player) || !(request>>arguments[0]>>arguments[1]>>arguments[2]>>arguments[3]) ||
     (!single_player && !(request>>arguments[4])) || request>>extra) {
   std::cout<<"error malformed"<<std::endl;
   continue;
  }
  std::uint64_t number=0;
  unsigned side=0;
  std::array<captain::ClientButtonSample,2> samples{};
  try {
   number=parse_unsigned(arguments[0].c_str(),maximum,"Invalid tick number");
   const auto sample=[&](unsigned start) {
    constexpr std::uint64_t buttons=0xcf;
    const auto held=parse_unsigned(arguments[start].c_str(),buttons,"Invalid button sample");
    const auto pressed=parse_unsigned(arguments[start+1].c_str(),buttons,"Invalid button sample");
    if((held&~buttons) || (pressed&~held))throw std::invalid_argument("Invalid button sample");
    return captain::ClientButtonSample{static_cast<std::uint8_t>(held),static_cast<std::uint8_t>(pressed)};
   };
   if(single_player) {
    if(arguments[1]=="away")side=1;
    else if(arguments[1]!="home")throw std::invalid_argument("Invalid player side");
    samples[side]=sample(2);
   } else {
    samples[0]=sample(1);
    samples[1]=sample(3);
   }
  } catch(const std::invalid_argument&) {
   std::cout<<"error malformed"<<std::endl;
   continue;
  }
  if(replay.ticks==maximum) {
   std::cout<<"error tick-limit"<<std::endl;
   continue;
  }
  if(number!=replay.ticks+1) {
   std::cout<<"error sequence "<<replay.ticks+1<<std::endl;
   continue;
  }
  if(single_player) {
   auto& player=pending[side];
   const auto& incoming=samples[side];
   if(player && (player->held!=incoming.held || player->pressed!=incoming.pressed)) {
    std::cout<<"error duplicate"<<std::endl;
    continue;
   }
   player=incoming;
   if(!pending[0] || !pending[1]) {
    std::cout<<"waiting "<<number<<std::endl;
    continue;
   }
   samples={*pending[0],*pending[1]};
   pending={};
  } else if(pending[0] || pending[1]) {
   std::cout<<"error waiting "<<number<<std::endl;
   continue;
  }
  if(capture) {
   try {capture->tick(replay.run,samples[0],samples[1]);}
   catch(const std::runtime_error&) {
    std::cout<<"error recording"<<std::endl;
    throw;
   }
  } else replay.run.tick(samples[0],samples[1]);
  replay.ticks=number;
  history[(number-1)%history.size()]={number,samples};
  publish(report);
 }
}
std::string read_file(const std::filesystem::path& path) {
 std::ifstream in(path,std::ios::binary);if(!in)throw std::runtime_error("Cannot open input file: "+path.u8string());
 std::string bytes{std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
 if(in.bad())throw std::runtime_error("Cannot read input file: "+path.u8string());
 return bytes;
}
void save_new_file(const std::filesystem::path& destination,const captain::MatchRuntimeState& state,const captain::MatchContentIdentity& identity) {
 namespace fs=std::filesystem;
 auto temporary=destination;
 temporary+=".tmp";
 if(fs::exists(destination) || fs::exists(temporary))throw std::runtime_error("Save destination or temporary file already exists");
 try {
  std::ofstream output(temporary,std::ios::binary|std::ios::trunc);if(!output)throw std::runtime_error("Cannot create temporary save");
  captain::write_match_save(output,state,identity);output.close();if(!output)throw std::runtime_error("Cannot finish temporary save");
  fs::rename(temporary,destination);
 } catch(...) {std::error_code ignored;fs::remove(temporary,ignored);throw;}
}
}
int main(int argc,char** argv) {
 const std::string_view command=argc>=2 ? argv[1] : "";
 const bool replica=command=="--practice-replica";
 if(replica || command=="--practice-replay") {
  if(argc<3) {
   std::cerr<<"Usage: captain-match-lab --practice-replay INPUT_LOG [--at-tick TICK] [--timeline]\n"
            <<"       captain-match-lab --practice-replica INPUT_LOG [--at-tick TICK|latest] [--input-log NEW_FILE]\n";
   return 2;
  }
  try {
   std::optional<std::uint64_t> at_tick;
   std::optional<std::filesystem::path> output;
   bool latest=false;
   bool timeline=false;
   for(int i=3;i<argc;) {
    const std::string_view option=argv[i++];
    if(option=="--timeline" && !replica && !timeline)timeline=true;
    else if(option=="--at-tick" && i<argc && !at_tick && !latest) {
     const std::string_view value=argv[i++];
     if(replica && value=="latest")latest=true;
     else at_tick=parse_unsigned(value.data(),std::numeric_limits<std::uint64_t>::max(),"Invalid practice replay tick");
    }
    else if(option=="--input-log" && replica && i<argc && !output)output=argument_path(i++,argv);
    else throw std::invalid_argument("Unknown, repeated or incomplete practice replay option");
   }
   std::ifstream input(argument_path(2,argv),std::ios::binary);
   if(!input)throw std::runtime_error("Cannot open practice input log");
   const auto observer=timeline ? practice_timeline(std::cout) : captain::PracticeReplayObserver{};
   if(replica) {
    if(!at_tick && !latest)at_tick=0;
    PracticeInputHistory history{};
    const auto remember=[&](std::uint64_t tick,captain::ClientButtonSample home,captain::ClientButtonSample away) {
     history[(tick-1)%history.size()]={tick,{home,away}};
    };
    if(output || latest) {
     const auto tail=latest ? captain::PracticeReplayTail::confirmed_prefix : captain::PracticeReplayTail::strict;
     auto continuation=captain::load_practice_continuation(input,at_tick,tail,remember);
     return serve_practice_replica({std::move(continuation.run),continuation.ticks},std::move(history),output,continuation.prefix);
    }
    auto replay=captain::replay_practice(input,at_tick,{},{},remember);
    return serve_practice_replica(std::move(replay),std::move(history));
   }
   auto replay=captain::replay_practice(input,at_tick,observer);
   const auto& match=replay.run.match;
   std::cout<<"Replayed "<<replay.ticks<<" ticks. Half "<<match.half()<<", "<<match.ticks_left()
            <<" ticks left, score "<<match.score()[0]<<'-'<<match.score()[1]<<".\n";
   if(const auto result=match.result()) {
    std::cout<<(*result==captain::PracticeResult::draw ? "Draw" :
               *result==captain::PracticeResult::home_win ? "Home win" : "Away win")<<'\n';
   }
   if(const auto& series=replay.run.series)
    std::cout<<"Series match "<<series->fixture_number(match)<<'/'<<series->count()<<" | "
             <<series->wins<<" wins, "<<series->draws<<" draws, "<<series->losses<<" losses\n";
   if(const auto& challenge=replay.run.challenge) {
    const auto status=challenge->status();
    constexpr std::array titles{"Pass challenge ","Recovery challenge ","Goal challenge "};
    const char* missed=replay.run.challenge_deadline()==captain::PracticeChallengeDeadline::full_time ?
                       " missed at full time" : " missed at halftime";
    std::cout<<titles.at(static_cast<unsigned>(challenge->type()))<<challenge->completed()<<'/'<<challenge->target()
             <<(status==captain::PracticeChallengeStatus::completed ? " completed" :
                status==captain::PracticeChallengeStatus::missed ? missed : " in progress")<<'\n';
   }
   if(replay.run.rebirth)std::cout<<"Rebirth points "<<replay.run.rebirth_points()<<'\n';
   return 0;
  } catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
 }
 if(argc<3){std::cerr<<"Usage: captain-match-lab CONTENT_PACK DEVELOPMENT_SESSION [RANDOM_INDEX | --demo SEED TICKS [options]]\n"
  <<"       captain-match-lab CONTENT_PACK --resume SAVE TICKS [options]\n"
  <<"Options: --distance FILE --velocity FILE --save NEW_FILE --restart-provider PACK; initial demo also: --ball-fractions X Y --retained-defense-action N\n";return 2;}
 try {
  const bool resume=std::string(argv[2])=="--resume";captain::MatchConfig config{};
  std::filesystem::path session_path,save_path,resume_path;
  std::optional<std::filesystem::path> distance_path,velocity_path,restart_provider_path;
  unsigned ticks=1;int option_start=argc;
  if(resume){
   if(argc<5)throw std::invalid_argument("Expected --resume SAVE TICKS");
   resume_path=argument_path(3,argv);
   ticks=parse_number(argv[4],10000,"Ticks must be 1..10000");option_start=5;
  } else {
   session_path=argument_path(2,argv);
   if(argc==4 && std::string(argv[3])!="--demo")config.random_index=static_cast<std::uint8_t>(parse_number(argv[3],255,"Random index must be 0..255"));
   else if(argc>3){
    if(argc<6 || std::string(argv[3])!="--demo")throw std::invalid_argument("Expected --demo SEED TICKS");
    config.mode=captain::MatchTimingMode::provisional_demo;config.seed=parse_number(argv[4],0xffffffffu,"Seed must be 1..4294967295");
    ticks=parse_number(argv[5],10000,"Ticks must be 1..10000");if(!config.seed)throw std::invalid_argument("Demo seed must be nonzero");option_start=6;
   }
  }
  if(!ticks)throw std::invalid_argument("Ticks must be nonzero");
  for(int i=option_start;i<argc;){const std::string option(argv[i++]);
   if(option=="--distance" && i<argc && !distance_path)distance_path=argument_path(i++,argv);
   else if(option=="--velocity" && i<argc && !velocity_path)velocity_path=argument_path(i++,argv);
   else if(option=="--restart-provider" && i<argc && !restart_provider_path)restart_provider_path=argument_path(i++,argv);
   else if(option=="--save" && i<argc && save_path.empty())save_path=argument_path(i++,argv);
   else if(option=="--ball-fractions" && !resume && config.mode==captain::MatchTimingMode::provisional_demo && i+1<argc && !config.ball_fraction){auto x=parse_number(argv[i++],255,"Ball fraction must be 0..255");auto y=parse_number(argv[i++],255,"Ball fraction must be 0..255");config.ball_fraction=captain::MatchBallFraction{static_cast<std::uint8_t>(x),static_cast<std::uint8_t>(y)};}
   else if(option=="--retained-defense-action" && !resume && config.mode==captain::MatchTimingMode::provisional_demo && i<argc && !config.retained_defense_action)config.retained_defense_action=static_cast<std::uint8_t>(parse_number(argv[i++],9,"Retained defensive action must be 0..9"));
   else throw std::invalid_argument("Invalid, incomplete or repeated option");
  }
  const auto pack_bytes=read_file(argument_path(1,argv));std::optional<std::string> distance_bytes,velocity_bytes;
  if(distance_path)distance_bytes=read_file(*distance_path);
  if(velocity_path)velocity_bytes=read_file(*velocity_path);
  const auto identity=captain::match_content_identity(pack_bytes,distance_bytes,velocity_bytes);
  std::istringstream pack(pack_bytes,std::ios::binary);captain::MatchContent content{captain::load_shot_content(pack)};
  if(restart_provider_path)
   content.restart_execution_provider=captain::load_restart_execution_provider(pack_bytes,read_file(*restart_provider_path));
  if(distance_bytes){std::istringstream source(*distance_bytes,std::ios::binary);content.pass_distance=captain::read_pass_distance_content(source);}
  if(velocity_bytes){std::istringstream source(*velocity_bytes);content.ball_velocity=captain::read_ball_velocity_content(source);}
  captain::MatchRuntimeState state{};
  if(resume){std::ifstream saved(resume_path,std::ios::binary);if(!saved)throw std::runtime_error("Cannot open match save");state=captain::load_match_save(saved,identity);}
  else {
   std::ifstream snapshot(session_path,std::ios::binary);if(!snapshot)throw std::runtime_error("Cannot open session snapshot");config.initial=captain::load_phase_session(snapshot);
   auto start=captain::create_match(config,content);if(start.unsupported){std::cerr<<"Unsupported: "<<captain::capability_name(*start.unsupported)<<'\n';return 1;}state=start.state;
  }
  if(state.mode==captain::MatchTimingMode::provisional_demo)std::cout<<"PROVISIONAL DEMO: simplified timing and random values; not original parity.\n";
  unsigned completed=0;
  for(unsigned i=0;i<ticks;++i){
   if(state.last_sequence==std::numeric_limits<std::uint64_t>::max())throw std::runtime_error("Input sequence exhausted");
   auto step=captain::step_match(state,{captain::MatchInputKind::tick,state.last_sequence+1},content);
   if(step.unsupported){std::cout<<"Runtime stopped after "<<completed<<" ticks: "<<captain::capability_name(*step.unsupported)<<'\n';break;}
   state=std::move(step.state);++completed;
   std::cout<<"sequence "<<state.last_sequence<<" phase "<<unsigned(state.session.phase)<<" random "<<unsigned(state.session.current.field.random_first)<<','<<unsigned(state.session.current.field.random_second)<<'\n';
  }
  if(!save_path.empty()){save_new_file(save_path,state,identity);std::cout<<"Saved runtime checkpoint: "<<save_path.u8string()<<'\n';}
  return 0;
 } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
