#include "classic_match_playback.hpp"
#include "classic_recording_revision.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace captain {
namespace {

std::ifstream open_recording_file(const std::filesystem::path& file) {
    std::ifstream source(file,std::ios::binary);
    if(!source)throw std::runtime_error("Cannot open Classic recording file "+file.filename().u8string());
    return source;
}

std::string read_line(std::istream& source) {
    std::array<char,128> line{};
    if(!source.getline(line.data(),line.size()) || source.eof())
        throw std::runtime_error("Incomplete or oversized Classic recording line");
    auto size=static_cast<std::size_t>(source.gcount()-1);
    if(size && line[size-1]=='\r')--size;
    return {line.data(),size};
}

std::array<std::uint64_t,6> read_input(std::string_view line) {
    std::array<std::uint64_t,6> fields{};
    for(std::size_t i=0;i<fields.size();++i) {
        const auto tab=line.find('\t');
        const auto token=line.substr(0,tab);
        if((tab==line.npos)!=(i+1==fields.size()) || token.empty())
            throw std::runtime_error("Malformed Classic recording input");
        const auto end=token.data()+token.size();
        const auto parsed=std::from_chars(token.data(),end,fields[i]);
        if(parsed.ec!=std::errc{} || parsed.ptr!=end)
            throw std::runtime_error("Malformed Classic recording input");
        line.remove_prefix(tab==line.npos ? line.size() : tab+1);
    }
    if(fields[1]>255 || fields[2]>255)throw std::runtime_error("Invalid Classic recording buttons");
    return fields;
}

std::string checkpoint_bytes(const MatchRuntimeState& state,const MatchContentIdentity& identity) {
    std::ostringstream output(std::ios::binary);
    write_match_save(output,state,identity);
    return output.str();
}

bool has_current_recording_rules(const std::filesystem::path& directory) {
    const auto file=directory/classic_recording_rules_file;
    if(!std::filesystem::exists(file))return false;
    auto source=open_recording_file(file);
    if(read_line(source)!=classic_recording_rules_magic ||
       read_line(source)!=classic_recording_rules_revision || source.peek()!=std::char_traits<char>::eof())
        throw std::runtime_error("Unsupported Classic recording rules revision");
    return true;
}

// Historical demo recordings predate these four corrected RAM-write boundaries.
// This adapter never runs live or in strict original-backed playback. Selection
// requires a complete byte-identical final checkpoint, not a relaxed comparison.
void apply_legacy_recorded_rules(const MatchRuntimeState& before,MatchRuntimeState& after) {
    const auto old_phase=before.session.phase;
    auto& session=after.session;
    if(old_phase==FieldSessionPhase::attack_choice_pending && before.session.action &&
       before.session.action->action==3 && session.phase==FieldSessionPhase::field_one_two_partner) {
        session.action->move_effect=before.session.action->move_effect;
        session.action->move_flags=before.session.action->move_flags;
        const auto& carrier=before.session.current.field.motion[
            field_motion_index(before.session.current.field.ball_owner)];
        after.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(carrier.x),
                                             static_cast<std::uint8_t>(carrier.y)};
    }
    if(old_phase==FieldSessionPhase::field_one_two_partner &&
       session.phase==FieldSessionPhase::human_action_menu)session.current.clock.ball_mode=0;
    if(session.phase==FieldSessionPhase::field_attack_prepared &&
       old_phase!=FieldSessionPhase::field_attack_prepared && session.current.field.side==0 &&
       before.session.recovery && session.recovery)
        session.recovery->opposing_player=before.session.recovery->opposing_player;
}

}

ClassicMatchPlayback::ClassicMatchPlayback(const std::filesystem::path& directory,const MatchContent& content,
                                           const MatchContentIdentity& identity)
    : content_(content) {
    auto start=open_recording_file(directory/"start.cmjmatch");
    state_=load_match_save(start,identity);
    const auto initial=std::make_unique<MatchRuntimeState>(state_);
    const bool current_rules=has_current_recording_rules(directory);
    auto log=open_recording_file(directory/"inputs.tsv");
    if(read_line(log)!="sequence\theld\tpressed\tphase\tclock\towner")
        throw std::runtime_error("Invalid Classic recording input header");
    std::vector<std::array<std::uint64_t,6>> rows;
    auto last_sequence=initial->last_sequence;
    while(log.peek()!=std::char_traits<char>::eof()) {
        const auto row=read_input(read_line(log));
        if(row[0]<=last_sequence || row[0]-last_sequence!=1)
            throw std::runtime_error("Nonconsecutive Classic recording sequence "+std::to_string(row[0]));
        last_sequence=row[0];rows.push_back(row);
    }
    if(log.bad())throw std::runtime_error("Cannot read Classic recording inputs");
    const auto replay=[&] {
      state_=*initial;inputs_.clear();checkpoints_.clear();passes_.clear();match_events_.clear();
      checkpoints_.push_back(state_);
      for(const auto& row:rows) {
        const ClientButtonSample buttons{static_cast<std::uint8_t>(row[1]),static_cast<std::uint8_t>(row[2])};
        const auto previous_phase=state_.session.phase;
        const auto outcome=step(buttons);
        if(state_.last_sequence!=row[0] || static_cast<unsigned>(state_.session.phase)!=row[3] ||
           state_.session.current.clock.remaining!=row[4] || state_.session.current.field.ball_owner!=row[5])
            throw std::runtime_error("Classic recording differs at sequence "+std::to_string(row[0]));
        inputs_.push_back(buttons);
        const auto phase=state_.session.phase;
        const bool halftime=phase==FieldSessionPhase::observed_period_display && previous_phase!=phase;
        const bool second_half_kickoff=phase==FieldSessionPhase::goal_kickoff_pending &&
                                       previous_phase==FieldSessionPhase::observed_interval_restart;
        if(outcome)passes_.push_back({inputs_.size(),*outcome});
        if(outcome || halftime || second_half_kickoff)match_events_.push_back(inputs_.size());
        if(inputs_.size()%checkpoint_interval==0)checkpoints_.push_back(state_);
      }
    };
    replay();

    const auto ending=directory/"end.cmjmatch";
    if(std::filesystem::exists(ending)) {
        auto saved=open_recording_file(ending);
        const auto end=std::make_unique<MatchRuntimeState>(load_match_save(saved,identity));
        const auto expected=checkpoint_bytes(*end,identity);
        if(expected!=checkpoint_bytes(state_,identity) && !current_rules &&
           initial->mode==MatchTimingMode::provisional_demo) {
            legacy_recorded_rules_=true;replay();
        }
        if(expected!=checkpoint_bytes(state_,identity))
            throw std::runtime_error("Classic recording differs from its final checkpoint");
    }
    state_=checkpoints_.front();
}

std::optional<PassOutcome> ClassicMatchPlayback::step(ClientButtonSample buttons) {
    const auto previous=legacy_recorded_rules_?std::make_unique<MatchRuntimeState>(state_):nullptr;
    const auto input=client_input(state_,buttons.held,buttons.pressed,true);
    auto next=std::make_unique<MatchStepResult>(step_match(state_,input,content_));
    if(next->unsupported)
        throw std::runtime_error("Classic recording stopped at sequence "+std::to_string(input.sequence)+
                                 ": "+capability_name(*next->unsupported));
    if(previous)apply_legacy_recorded_rules(*previous,next->state);
    state_=std::move(next->state);
    return next->pass_outcome;
}

void ClassicMatchPlayback::move_to(std::size_t target) {
    const auto checkpoint=target/checkpoint_interval;
    const auto at=checkpoint*checkpoint_interval;
    if(tick_>target || at>tick_) {
        state_=checkpoints_[checkpoint];
        tick_=at;
    }
    while(tick_<target) {
        step(inputs_[tick_]);
        ++tick_;
    }
}

void ClassicMatchPlayback::seek(std::uint64_t sequence) {
    const auto first=checkpoints_.front().last_sequence;
    if(sequence<first || sequence>last_sequence())
        throw std::out_of_range("Requested sequence is outside the Classic recording");
    pause();
    move_to(static_cast<std::size_t>(sequence-first));
}

std::optional<PassOutcome> ClassicMatchPlayback::pass_outcome() const {
    const auto next=std::upper_bound(passes_.begin(),passes_.end(),tick_,
        [](std::size_t tick,const PassNotice& notice){return tick<notice.tick;});
    if(next==passes_.begin() || tick_-(next-1)->tick>=pass_notice_seconds*ticks_per_second)
        return std::nullopt;
    return (next-1)->outcome;
}

void ClassicMatchPlayback::advance(unsigned ticks) {
    if(!playing_)return;
    move_to(tick_+std::min<std::size_t>(inputs_.size()-tick_,ticks));
    if(tick_==inputs_.size())pause();
}

void ClassicMatchPlayback::control(PlaybackControl command) {
    if(command==PlaybackControl::toggle) {
        if(playing_)pause();
        else if(!inputs_.empty()) {
            if(tick_==inputs_.size())move_to(0);
            playing_=true;
        }
        return;
    }
    pause();
    switch(command) {
    case PlaybackControl::toggle:break;
    case PlaybackControl::first:move_to(0);break;
    case PlaybackControl::last:move_to(inputs_.size());break;
    case PlaybackControl::backward_tick:move_to(tick_-std::min<std::size_t>(tick_,1));break;
    case PlaybackControl::forward_tick:move_to(tick_+std::min<std::size_t>(inputs_.size()-tick_,1));break;
    case PlaybackControl::backward_second:
        move_to(tick_-std::min<std::size_t>(tick_,ticks_per_second));break;
    case PlaybackControl::forward_second:
        move_to(tick_+std::min<std::size_t>(inputs_.size()-tick_,ticks_per_second));break;
    case PlaybackControl::previous_match_event: {
        const auto event=std::lower_bound(match_events_.begin(),match_events_.end(),tick_);
        if(event!=match_events_.begin())move_to(*(event-1));
        break;
    }
    case PlaybackControl::next_match_event: {
        const auto event=std::upper_bound(match_events_.begin(),match_events_.end(),tick_);
        if(event!=match_events_.end())move_to(*event);
        break;
    }
    }
}

}
