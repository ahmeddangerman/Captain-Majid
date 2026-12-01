#include "captain/rebirth_scenario.hpp"
#include <algorithm>
#include <charconv>
#include <istream>
#include <map>
#include <ostream>
#include <stdexcept>

namespace captain {
namespace {
constexpr std::array<const char*,3> description_fields{"text_en","text_ar","text_ja"};
constexpr std::array<std::string_view,3> trigger_names{"passes","recoveries","goals"};
constexpr std::array<std::string_view,3> difficulty_names{"original","story","hard"};
// These stable scenario identifiers correspond to the numbered PracticeMatch lineups.
constexpr std::array<std::string_view,3> fixture_ids{"harbor-summit","slate-river","quarry-vale"};

unsigned scenario_number(std::string_view value,unsigned minimum,unsigned maximum,std::string_view name) {
 unsigned result=0;
 const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result);
 if(parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size() || result<minimum || result>maximum)
  throw std::invalid_argument("Rebirth "+std::string(name)+" must be "+std::to_string(minimum)+" to "+std::to_string(maximum));
 return result;
}

std::string next_line(std::istream& input) {
 std::array<char,514> buffer;
 input.getline(buffer.data(),static_cast<std::streamsize>(buffer.size()));
 if(input.fail())throw std::invalid_argument("Missing or oversized Rebirth scenario line");
 auto size=static_cast<std::size_t>(input.gcount());
 if(!input.eof())--size; // getline counted the delimiter.
 if(size && buffer[size-1]=='\r')--size;
 return {buffer.data(),size};
}
}

PracticeRun start_rebirth(std::istream& input,std::optional<PracticeLineup> custom_fixture) {
 auto header=next_line(input);
 constexpr std::string_view bom="\xef\xbb\xbf";
 if(header.compare(0,bom.size(),bom)==0)header.erase(0,bom.size());
 if(header!="rebirth 1")throw std::invalid_argument("Expected a version 1 Rebirth scenario");
 std::map<std::string,std::string> fields;
 while(input.peek()!=std::char_traits<char>::eof()) {
  const auto line=next_line(input);
  const auto equals=line.find('=');
  if(equals==std::string::npos || !equals)throw std::invalid_argument("Expected a Rebirth scenario field and value");
  const auto key=line.substr(0,equals);
  if(!fields.emplace(key,line.substr(equals+1)).second)throw std::invalid_argument("Repeated Rebirth scenario field "+key);
  if(fields.size()>12)throw std::invalid_argument("Too many fields for a version 1 Rebirth scenario");
 }
 if(input.bad())throw std::invalid_argument("Cannot read Rebirth scenario");
 fields.emplace("dribble_speed",std::to_string(PracticeOpenPlayRules::standard_dribble_speed));
 fields.emplace("difficulty","original");
 if(custom_fixture && fields.count("fixture"))
  throw std::invalid_argument("Choose either a built-in Rebirth fixture or a custom fixture file");
 fields.emplace("fixture",fixture_ids.front());
 fields.emplace("deadline","half-time");
 fields.emplace("goalkeepers","off");
 const auto take=[&](const char* key) {
  auto entry=fields.extract(key);
  if(!entry)throw std::invalid_argument(std::string("Missing Rebirth scenario field ")+key);
  return std::move(entry.mapped());
 };

 auto scenario=std::make_shared<RebirthScenario>();
 scenario->half_seconds=scenario_number(take("half_seconds"),5,600,"half_seconds");
 const auto trigger=take("trigger");
 const auto objective=std::find(trigger_names.begin(),trigger_names.end(),trigger);
 if(objective==trigger_names.end())throw std::invalid_argument("Rebirth trigger must be passes, recoveries or goals");
 scenario->trigger=static_cast<PracticeChallengeType>(objective-trigger_names.begin());
 scenario->target=scenario_number(take("target"),1,PracticeChallenge::maximum_target,"target");
 scenario->reward=scenario_number(take("reward"),0,99999,"reward");
 const auto deadline=take("deadline");
 if(deadline=="full-time")scenario->deadline=PracticeChallengeDeadline::full_time;
 else if(deadline!="half-time")throw std::invalid_argument("Rebirth deadline must be half-time or full-time");
 scenario->rules.dribble_speed=static_cast<int>(scenario_number(take("dribble_speed"),1,4,"dribble_speed"));
 const auto goalkeepers=take("goalkeepers");
 if(goalkeepers=="on")scenario->goalkeepers=true;
 else if(goalkeepers!="off")throw std::invalid_argument("Rebirth goalkeepers must be on or off");
 const auto difficulty=take("difficulty");
 const auto found=std::find(difficulty_names.begin(),difficulty_names.end(),difficulty);
 if(found==difficulty_names.end())throw std::invalid_argument("Rebirth difficulty must be original, story or hard");
 scenario->rules.difficulty=static_cast<PracticeDifficulty>(found-difficulty_names.begin());
 const auto fixture=take("fixture");
 const auto lineup=std::find(fixture_ids.begin(),fixture_ids.end(),fixture);
 if(lineup==fixture_ids.end())throw std::invalid_argument("Unknown Rebirth fixture "+fixture);
 scenario->lineup=1+static_cast<unsigned>(lineup-fixture_ids.begin());
 for(unsigned language=0;language<scenario->descriptions.size();++language) {
  auto description=take(description_fields[language]);
  (void)decode_rebirth_description(description);
  scenario->descriptions[language]=std::move(description);
 }
 if(!fields.empty())throw std::invalid_argument("Unknown Rebirth scenario field "+fields.begin()->first);
 const auto rules=scenario->goalkeepers ? PracticeRules::goalkeeping : PracticeRules::prototype;
 auto match=custom_fixture ? PracticeMatch(scenario->half_seconds,std::move(*custom_fixture),rules)
                           : PracticeMatch(scenario->half_seconds,scenario->lineup,rules);
 PracticeRun run{std::move(match),
                 PracticeChallenge(scenario->target,scenario->trigger)};
 run.rebirth=std::move(scenario);
 return run;
}

void write_rebirth_scenario(std::ostream& output,const RebirthScenario& scenario) {
 output<<"rebirth 1\nhalf_seconds="<<std::to_string(scenario.half_seconds)
       <<"\ntrigger="<<trigger_names.at(static_cast<unsigned>(scenario.trigger))
       <<"\ntarget="<<std::to_string(scenario.target)<<"\nreward="<<std::to_string(scenario.reward);
 for(unsigned language=0;language<scenario.descriptions.size();++language)
  output<<'\n'<<description_fields[language]<<'='<<scenario.descriptions[language];
 if(scenario.rules.dribble_speed!=PracticeOpenPlayRules::standard_dribble_speed)
  output<<"\ndribble_speed="<<std::to_string(scenario.rules.dribble_speed);
 if(scenario.rules.difficulty!=PracticeDifficulty::original)
  output<<"\ndifficulty="<<difficulty_names.at(static_cast<unsigned>(scenario.rules.difficulty));
 if(scenario.lineup!=1)output<<"\nfixture="<<fixture_ids.at(scenario.lineup-1);
 if(scenario.deadline==PracticeChallengeDeadline::full_time)output<<"\ndeadline=full-time";
 if(scenario.goalkeepers)output<<"\ngoalkeepers=on";
 output<<'\n';
}

}
