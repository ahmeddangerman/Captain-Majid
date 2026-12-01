#include "captain/practice_catalog.hpp"
#include "captain/practice_run.hpp"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
PracticeLineup load_fixture_file(const std::filesystem::path& path) {
 try {
  std::ifstream source(path,std::ios::binary);
  if(!source)throw std::runtime_error("Cannot open the file");
  return load_practice_lineup(source);
 } catch(const std::exception& error) {
  throw std::runtime_error("Cannot load fixture "+path.filename().u8string()+" ("+error.what()+")");
 }
}

std::string_view trimmed(std::string_view line) {
 const auto start=line.find_first_not_of(" \t\r");
 if(start==std::string_view::npos)return {};
 return line.substr(start,line.find_last_not_of(" \t\r")-start+1);
}

PracticeTeam load_team_file(const std::filesystem::path& path) {
 try {
  std::ifstream source(path,std::ios::binary);
  if(!source)throw std::runtime_error("Cannot open the file");
  return load_practice_team(source);
 } catch(const std::exception& error) {
  throw std::runtime_error("Cannot load team "+path.filename().u8string()+" ("+error.what()+")");
 }
}

PracticeLineup pair_teams(const std::filesystem::path& directory,std::string_view paths) {
 const auto separator=paths.find('|');
 if(separator==paths.npos || paths.find('|',separator+1)!=paths.npos)
  throw std::invalid_argument("Expected a home team and an away team separated by |");
 const auto home_path=std::filesystem::u8path(trimmed(paths.substr(0,separator)));
 const auto away_path=std::filesystem::u8path(trimmed(paths.substr(separator+1)));
 if(home_path.empty() || away_path.empty() || home_path.has_root_path() || away_path.has_root_path())
  throw std::invalid_argument("Team paths must be relative to the schedule");
 auto home=load_team_file(directory/home_path);
 auto away=load_team_file(directory/away_path);
 if(home.formation.size()!=away.formation.size())
  throw std::invalid_argument("Both teams must have the same number of players");
 for(auto& point:away.formation)point.x=PracticeMatch::pitch_width-point.x;
 home.formation.insert(home.formation.end(),away.formation.begin(),away.formation.end());
 return {std::move(home.name),std::move(away.name),std::move(home.formation)};
}

std::vector<std::filesystem::path> catalog_files(const std::filesystem::path& directory,
                                                std::string_view extension) {
 std::vector<std::filesystem::path> paths;
 for(const auto& entry:std::filesystem::directory_iterator(directory))
  if(entry.path().extension()==extension && entry.is_regular_file())paths.push_back(entry.path());
 std::sort(paths.begin(),paths.end(),[](const auto& left,const auto& right) {
  return left.filename().u8string()<right.filename().u8string();
 });
 return paths;
}
}

std::vector<PracticeLineup> load_practice_lineups(const std::filesystem::path& directory) {
 const auto paths=catalog_files(directory,".txt");
 std::vector<PracticeLineup> lineups;
 lineups.reserve(paths.size());
 for(const auto& path:paths)lineups.push_back(load_fixture_file(path));
 return lineups;
}

std::vector<std::filesystem::path> load_practice_schedule_catalog(const std::filesystem::path& directory) {
 return catalog_files(directory,".series");
}

std::vector<PracticeLineup> load_practice_schedule(const std::filesystem::path& manifest) {
 std::ifstream source(manifest,std::ios::binary);
 if(!source)throw std::runtime_error("Cannot open the practice series schedule");
 char buffer[4098];
 if(!source.getline(buffer,sizeof(buffer)))throw std::runtime_error("Invalid practice series schedule header");
 auto line=trimmed(std::string_view(buffer,static_cast<std::size_t>(source.gcount()-(source.eof() ? 0 : 1))));
 constexpr std::string_view bom="\xef\xbb\xbf";
 if(line.substr(0,bom.size())==bom)line.remove_prefix(bom.size());
 if(line!="CAPTAIN_SERIES1")throw std::runtime_error("Invalid practice series schedule header");
 std::vector<PracticeLineup> schedule;
 unsigned line_number=1;
 while(source.getline(buffer,sizeof(buffer))) {
  ++line_number;
  line=trimmed(std::string_view(buffer,static_cast<std::size_t>(source.gcount()-(source.eof() ? 0 : 1))));
  if(line.empty() || line.front()=='#')continue;
  if(schedule.size()==PracticeSeries::maximum_fixtures)
   throw std::runtime_error("Practice series schedules require 2 to 12 fixtures");
  const auto separator=line.find_first_of(" \t");
  const auto command=line.substr(0,separator);
  const auto value=separator==line.npos ? std::string_view{} : trimmed(line.substr(separator));
  try {
   if(value.empty() || value.find('\0')!=value.npos)throw std::invalid_argument("Expected a fixture entry");
   if(command=="builtin") {
    unsigned number=0;
    const auto end=value.data()+value.size();
    const auto parsed=std::from_chars(value.data(),end,number);
    if(parsed.ec!=std::errc{} || parsed.ptr!=end)throw std::invalid_argument("Expected a built-in lineup number");
    schedule.push_back(PracticeMatch::lineup_data(number));
   } else if(command=="fixture") {
    const auto relative=std::filesystem::u8path(value);
    if(relative.has_root_path())throw std::invalid_argument("Fixture paths must be relative to the schedule");
    schedule.push_back(load_fixture_file(manifest.parent_path()/relative));
   } else if(command=="teams") {
    schedule.push_back(pair_teams(manifest.parent_path(),value));
   } else throw std::invalid_argument("Expected builtin, fixture or teams");
  } catch(const std::exception& error) {
   throw std::runtime_error("Practice series schedule line "+std::to_string(line_number)+" ("+error.what()+")");
  }
 }
 if(source.bad() || !source.eof())throw std::runtime_error("Cannot read the practice series schedule");
 if(schedule.size()<PracticeSeries::minimum_fixtures)
  throw std::runtime_error("Practice series schedules require 2 to 12 fixtures");
 return schedule;
}

}
