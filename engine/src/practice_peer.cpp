#include "captain/practice_peer.hpp"
#include "captain/practice_capture.hpp"
#include <algorithm>
#include <charconv>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace captain {
namespace {
constexpr unsigned button_mask=0xcf;
// A full batch fits in one bounded TCP reply, including four bytes encoded
// as decimal values for every tick.
constexpr std::size_t recovery_batch=32;

bool valid_buttons(std::uint64_t held,std::uint64_t pressed) {
    return !(held & ~std::uint64_t{button_mask}) && !(pressed & ~held);
}

std::uint64_t read_number(std::istream& input) {
    std::string token;
    std::uint64_t value=0;
    input>>token;
    const auto parsed=std::from_chars(token.data(),token.data()+token.size(),value);
    if(parsed.ec!=std::errc{} || parsed.ptr!=token.data()+token.size())
        throw std::runtime_error("Invalid number from the match host");
    return value;
}

ClientButtonSample read_buttons(std::istream& input) {
    const auto held=read_number(input),pressed=read_number(input);
    if(!valid_buttons(held,pressed))throw std::runtime_error("Invalid buttons from the match host");
    return {static_cast<std::uint8_t>(held),static_cast<std::uint8_t>(pressed)};
}

bool same_buttons(ClientButtonSample first,ClientButtonSample second) {
    return first.held==second.held && first.pressed==second.pressed;
}

std::string read_checkpoint(std::istream& message) {
    std::string checkpoint;
    if(message.get()!=' ' || !std::getline(message,checkpoint) || checkpoint.empty())
        throw std::runtime_error("Invalid state from the match host");
    return checkpoint;
}
}

std::uint64_t practice_configuration(const PracticeRun& run) {
    const auto& match=run.match;
    std::ostringstream layout;
    layout.imbue(std::locale::classic());
    layout<<"practice-2 "<<match.half_seconds()<<' '<<static_cast<unsigned>(match.rules())<<' '
          <<static_cast<unsigned>(match.pass_order())<<' '<<static_cast<unsigned>(match.controllers())<<' '
          <<(run.challenge ? run.challenge->target() : 0)<<' '
          <<(run.challenge ? static_cast<unsigned>(run.challenge->type()) : 0)<<' '
          <<(run.series ? run.series->count() : 0)<<'\n';
    const auto add_fixture=[&](const PracticeLineup& lineup) {
        // Peers can localize display names independently.
        layout<<lineup.formation.size();
        for(const auto point:lineup.formation)layout<<' '<<point.x<<' '<<point.y;
        layout<<'\n';
    };
    if(run.series) {
        for(unsigned index=0;index<run.series->count();++index)
            add_fixture(run.series->schedule ? run.series->schedule->at(index) : PracticeMatch::lineup_data(index+1));
    } else add_fixture(match.lineup_data());
    std::uint64_t fingerprint=14695981039346656037ULL;
    for(const unsigned char byte:layout.str()) {
        fingerprint^=byte;
        fingerprint*=1099511628211ULL;
    }
    return fingerprint;
}

std::string practice_peer_checkpoint(const PracticeRun& run) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output<<run.checkpoint()<<" |";
    for(const auto& team:run.statistics)
        output<<' '<<team.passes<<' '<<team.shots<<' '<<team.tackles<<' '<<team.interceptions<<' '<<team.saves<<' '<<team.fouls;
    return output.str();
}

PracticePeer::PracticePeer(const PracticeRun& run,PracticeSeat seat,std::uint64_t tick)
    :seat_(seat),configuration_(practice_configuration(run)),tick_(tick) {
    if(!run.match.local_versus())throw std::invalid_argument("A shared match requires a Local Versus fixture");
}

std::string PracticePeer::join_command() const {
    return std::string(seat_==PracticeSeat::home ? "join home " : "join away ")+std::to_string(configuration_)+" report";
}

std::string PracticePeer::rejoin_command() {
    recovery_.reset();
    batched_history_=true;
    prior_input_pending_=submitted_.has_value();
    stage_=Stage::sync_reply;
    return join_command();
}

std::string PracticePeer::submit(ClientButtonSample sample) {
    if(!ready() || tick_==std::numeric_limits<std::uint64_t>::max() || !valid_buttons(sample.held,sample.pressed))
        throw std::runtime_error("Cannot submit the next shared match input");
    sample.held |= deferred_pressed_;
    sample.pressed |= deferred_pressed_;
    deferred_pressed_=0;
    submitted_=sample;
    prior_input_pending_=false;
    stage_=Stage::input_reply;
    return "input "+std::to_string(tick_+1)+" "+std::to_string(sample.held)+" "+std::to_string(sample.pressed);
}

std::string PracticePeer::poll_state() {
    if(ready())stage_=Stage::idle_reply;
    else if(waiting_for_input())stage_=Stage::state_reply;
    else throw std::runtime_error("Unexpected shared match state request");
    return "state";
}

std::size_t PracticePeer::recovery_count() const {
    const auto remaining=recovery_->target-tick_-recovery_->history.size();
    return batched_history_ && remaining>=4 ? std::min<std::uint64_t>(remaining,recovery_batch) : 1;
}

std::string PracticePeer::recovery_request() const {
    const auto first=std::to_string(tick_+1+recovery_->history.size());
    const auto count=recovery_count();
    if(count==1)return "history "+first;
    return "recent "+first+" "+std::to_string(count);
}

std::string PracticePeer::recover_inputs(PracticeRun& run,std::string_view kind,std::uint64_t first,
                                         std::istream& message,PracticeCapture* capture) {
    const auto count=recovery_count();
    const auto expected_kind=count==1 ? "history" : "recent";
    if(first!=tick_+1+recovery_->history.size() || kind!=expected_kind)
        throw std::runtime_error("Unexpected shared match history range");
    if(count>1 && read_number(message)!=count)
        throw std::runtime_error("Unexpected shared match history length");
    std::array<Inputs,recovery_batch> inputs{};
    for(std::size_t i=0;i<count;++i)inputs[i]={read_buttons(message),read_buttons(message)};
    std::string extra;
    if(message>>extra)throw std::runtime_error("Unexpected data in the confirmed inputs");
    if(!recovery_->submitted.empty()) {
        const auto offset=recovery_->history.size();
        for(std::size_t i=0;i<count;++i) {
            if(!same_buttons(inputs[i][seat_==PracticeSeat::away],recovery_->submitted[offset+i]))
                throw std::runtime_error("The match host returned different player inputs");
        }
    }
    auto candidate=recovery_->run;
    for(std::size_t i=0;i<count;++i)candidate.tick(inputs[i][0],inputs[i][1]);
    const auto number=tick_+recovery_->history.size()+count;
    if(number!=recovery_->target) {
        recovery_->history.insert(recovery_->history.end(),inputs.begin(),inputs.begin()+count);
        recovery_->run=std::move(candidate);
        return recovery_request();
    }
    if(practice_peer_checkpoint(candidate)!=expected_checkpoint_)
        throw std::runtime_error("The recent inputs produced a different match position");
    const auto first_sample=recovery_->history.empty() ? inputs[0] : recovery_->history.front();
    if(capture) {
        recovery_->history.insert(recovery_->history.end(),inputs.begin(),inputs.begin()+count);
        for(const auto& step:recovery_->history) {
            capture->tick(run,step[0],step[1]);
            ++tick_;
        }
    } else run=std::move(candidate);
    preserve_press(first_sample[seat_==PracticeSeat::away]);
    tick_=number;
    recovery_.reset();
    stage_=Stage::sync_reply;
    return "state";
}

void PracticePeer::preserve_press(ClientButtonSample committed) {
    if(prior_input_pending_ && submitted_)deferred_pressed_ |= submitted_->pressed & ~committed.pressed;
    prior_input_pending_=false;
    submitted_.reset();
}

void PracticePeer::confirm_tick(PracticeRun& run,std::uint64_t number,Inputs inputs,
                                std::string_view checkpoint,PracticeCapture* capture) {
    const auto own=inputs[seat_==PracticeSeat::away];
    if(!submitted_ || (!prior_input_pending_ && !same_buttons(own,*submitted_)))
        throw std::runtime_error("The match host returned different player inputs");
    apply_confirmed_tick(run,number,inputs,checkpoint,capture);
    preserve_press(own);
    stage_=Stage::ready;
}

void PracticePeer::apply_confirmed_tick(PracticeRun& run,std::uint64_t number,Inputs inputs,
                                        std::string_view checkpoint,PracticeCapture* capture) {
    auto candidate=run;
    candidate.tick(inputs[0],inputs[1]);
    if(practice_peer_checkpoint(candidate)!=checkpoint)
        throw std::runtime_error("The confirmed inputs produced a different match position");
    if(capture)capture->tick(run,inputs[0],inputs[1]);
    else run=std::move(candidate);
    tick_=number;
}

void PracticePeer::commit_buffered_input(PracticeRun& run,std::string_view response,ClientButtonSample submitted,
                                         PracticeCapture* capture) {
    if(!ready() || tick_==std::numeric_limits<std::uint64_t>::max())
        throw std::runtime_error("Unexpected buffered match reply");
    if(!response.empty() && response.back()=='\r')response.remove_suffix(1);
    std::istringstream message{std::string(response)};
    message.imbue(std::locale::classic());
    std::string kind;
    message>>kind;
    const auto number=read_number(message);
    if(kind!="confirmed" || number!=tick_+1)
        throw std::runtime_error("Unexpected buffered match tick");
    const Inputs inputs{read_buttons(message),read_buttons(message)};
    if(!same_buttons(inputs[seat_==PracticeSeat::away],submitted))
        throw std::runtime_error("The match host returned different player inputs");
    apply_confirmed_tick(run,number,inputs,read_checkpoint(message),capture);
}

std::optional<std::string> PracticePeer::accept(PracticeRun& run,std::string_view response,PracticeCapture* capture,
                                                std::vector<ClientButtonSample> pending) {
    if(ready() || waiting_for_input())throw std::runtime_error("Unexpected reply from the match host");
    if(!response.empty() && response.back()=='\r')response.remove_suffix(1);
    std::istringstream message{std::string(response)};
    message.imbue(std::locale::classic());
    std::string kind,extra;
    message>>kind;
    if(kind=="error") {
        std::string reason;
        message>>reason;
        if(reason=="configuration" && stage_==Stage::sync_reply && !(message>>extra))
            throw std::runtime_error("Use this match's kickoff or save.");
        if(reason=="sequence" && stage_==Stage::input_reply) {
            const auto expected=read_number(message);
            if(expected>tick_+1 && !(message>>extra)) {
                prior_input_pending_=true;
                stage_=Stage::sync_reply;
                return "state";
            }
        }
        if(reason=="duplicate" && stage_==Stage::input_reply && !(message>>extra)) {
            // A prior connection for this seat may have left its sample staged.
            prior_input_pending_=true;
            stage_=Stage::waiting;
            return {};
        }
        if(reason=="malformed" && stage_==Stage::recovering && recovery_count()>1 && !(message>>extra)) {
            batched_history_=false;
            return recovery_request();
        }
        if(reason=="history-unavailable" && stage_==Stage::recovering)
            throw std::runtime_error("The match host no longer has those inputs. Use a newer recording to rejoin.");
        throw std::runtime_error("The match host rejected the request");
    }
    const auto number=read_number(message);
    if(kind=="confirmed" && stage_==Stage::input_reply) {
        if(number!=tick_+1)throw std::runtime_error("Unexpected shared match tick");
        const auto home=read_buttons(message),away=read_buttons(message);
        confirm_tick(run,number,{home,away},read_checkpoint(message),capture);
        return {};
    }
    if(stage_==Stage::recovering)return recover_inputs(run,kind,number,message,capture);
    if(stage_==Stage::history_reply) {
        if(kind!="history" || number!=tick_+1)throw std::runtime_error("Unexpected shared match tick");
        const auto home=read_buttons(message),away=read_buttons(message);
        if(message>>extra)throw std::runtime_error("Unexpected data in the confirmed inputs");
        confirm_tick(run,number,{home,away},expected_checkpoint_,capture);
        return {};
    }
    if(stage_==Stage::input_reply && kind=="waiting" && number==tick_+1 && !(message>>extra)) {
        stage_=Stage::waiting;
        return {};
    }
    if(kind!="ok")throw std::runtime_error("Invalid state from the match host");
    auto checkpoint=read_checkpoint(message);
    if(stage_==Stage::sync_reply || stage_==Stage::idle_reply) {
        if(number>tick_) {
            if(!pending.empty() && number-tick_>pending.size())
                throw std::runtime_error("The match host advanced beyond the submitted inputs");
            if(number-tick_>practice_recent_ticks)
                throw std::runtime_error("The saved position is too old. Use a newer recording to rejoin.");
            auto recovery=Recovery{run,number,{},std::move(pending)};
            recovery.history.reserve(static_cast<std::size_t>(number-tick_));
            recovery_=std::move(recovery);
            expected_checkpoint_=std::move(checkpoint);
            stage_=Stage::recovering;
            return recovery_request();
        }
        if(number!=tick_ || checkpoint!=practice_peer_checkpoint(run))
            throw std::runtime_error("The saved position differs from the match host");
        stage_=Stage::ready;
        if(submitted_)return submit(*submitted_);
        return {};
    }
    if(stage_==Stage::state_reply && number==tick_) {
        if(checkpoint!=practice_peer_checkpoint(run))
            throw std::runtime_error("The saved position differs from the match host");
        stage_=Stage::waiting;
        return {};
    }
    if(number!=tick_+1)throw std::runtime_error("The match host skipped a tick");
    expected_checkpoint_=std::move(checkpoint);
    stage_=Stage::history_reply;
    return "history "+std::to_string(number);
}

}
