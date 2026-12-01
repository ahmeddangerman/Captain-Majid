#undef NDEBUG
#include "captain/practice_peer.hpp"
#include <cassert>
#include <stdexcept>

using namespace captain;

void check_configuration_rejection() {
    PracticeRun run{PracticeMatch(60,1,latest_team_practice_rules,PracticeControllers::versus)};
    PracticePeer away(run,PracticeSeat::away,0);
    const auto initial=practice_peer_checkpoint(run);
    const auto join=away.join_command();

    std::string diagnostic;
    try {away.accept(run,"error configuration\r");}
    catch(const std::runtime_error& error) {diagnostic=error.what();}
    assert(diagnostic=="Use this match's kickoff or save.");
    assert(!away.ready() && away.tick()==0 && practice_peer_checkpoint(run)==initial);

    assert(away.join_command()==join);
    assert(!away.accept(run,"ok 0 "+initial) && away.ready());
}

void check_live_stream() {
    PracticeRun run{PracticeMatch(5,1,latest_team_practice_rules,PracticeControllers::versus)};
    auto authority=run;
    const auto initial=practice_peer_checkpoint(run);
    PracticePeer home(run,PracticeSeat::home,0);
    assert(!home.accept(run,"ok 0 "+initial));
    const ClientButtonSample kickoff{128,128};
    authority.tick(kickoff,{2,0});
    const auto kickoff_state=practice_peer_checkpoint(authority);
    const std::string body=" 128 128 2 0 ";
    for(const auto& reply:{"confirmed 2"+body+kickoff_state,
                           "confirmed 1 128 128 2 16 "+kickoff_state,
                           "confirmed 1 128 0 2 0 "+kickoff_state,
                           "confirmed 1 128 128 2 "+kickoff_state,
                           "confirmed 1"+body+initial}) {
        bool rejected=false;
        try {home.commit_buffered_input(run,reply,kickoff);}
        catch(const std::runtime_error&) {rejected=true;}
        assert(rejected && home.tick()==0 && practice_peer_checkpoint(run)==initial);
    }
    home.commit_buffered_input(run,"confirmed 1"+body+kickoff_state+"\r",kickoff);
    assert(home.ready() && home.tick()==1 && practice_peer_checkpoint(run)==kickoff_state);
    authority.tick({},{});
    const auto checkpoint=practice_peer_checkpoint(authority);
    home.commit_buffered_input(run,"confirmed 2 0 0 0 0 "+checkpoint,{});
    assert(home.ready() && home.tick()==2 && practice_peer_checkpoint(run)==checkpoint);

    PracticeRun restarted{PracticeMatch(5,1,latest_team_practice_rules,PracticeControllers::versus)};
    PracticePeer backfill(restarted,PracticeSeat::home,0);
    const std::vector<ClientButtonSample> queued{kickoff,{},{4,4}};
    assert(backfill.accept(restarted,"ok 2 "+checkpoint,nullptr,queued)=="history 1");
    assert(backfill.accept(restarted,"history 1 128 128 2 0")=="history 2");
    bool wrong_input=false;
    try {backfill.accept(restarted,"history 2 4 4 0 0");}
    catch(const std::runtime_error&) {wrong_input=true;}
    assert(wrong_input && backfill.tick()==0 && practice_peer_checkpoint(restarted)==initial);
    assert(backfill.accept(restarted,"history 2 0 0 0 0")=="state");
    assert(backfill.tick()==2 && practice_peer_checkpoint(restarted)==checkpoint);
}

int main() {
    check_configuration_rejection();
    check_live_stream();
    PracticeRun local{PracticeMatch(5,1,latest_team_practice_rules,PracticeControllers::versus)};
    auto authority=local;
    PracticePeer peer(local,PracticeSeat::home,0);
    assert(peer.join_command()=="join home "+std::to_string(practice_configuration(local))+" report");
    const auto original=local.checkpoint();
    const auto original_report=practice_peer_checkpoint(local);
    const auto reject=[&](const std::string& response) {
        const auto before=local.checkpoint();
        bool rejected=false;
        try {peer.accept(local,response);}
        catch(const std::runtime_error&) {rejected=true;}
        assert(rejected && local.checkpoint()==before);
    };
    reject("ok 257 "+original_report);
    auto different_report=local;
    ++different_report.statistics[0].shots;
    assert(different_report.checkpoint()==original);
    reject("ok 0 "+practice_peer_checkpoint(different_report));
    assert(!peer.accept(local,"ok 0 "+original_report));
    assert(peer.ready() && peer.poll_state()=="state");
    assert(!peer.accept(local,"ok 0 "+original_report) && peer.ready());

    assert(peer.ready() && peer.submit({128,128})=="input 1 128 128");
    assert(!peer.accept(local,"waiting 1") && peer.waiting_for_input());
    assert(peer.poll_state()=="state");
    reject("ok 0 changed state");
    assert(!peer.accept(local,"ok 0 "+original_report) && peer.waiting_for_input());
    authority.tick({128,128});
    assert(peer.poll_state()=="state");
    assert(peer.accept(local,"ok 1 "+practice_peer_checkpoint(authority))=="history 1");
    assert(local.checkpoint()==original);
    reject("history 2 128 128 0 0");
    reject("history 1 0 0 0 0");
    reject("history 1 128 128 16 0");
    assert(!peer.accept(local,"history 1 128 128 0 0\r"));
    assert(peer.tick()==1 && local.checkpoint()==authority.checkpoint());

    assert(peer.ready() && peer.submit({8,0})=="input 2 8 0");
    reject("ok 3 "+practice_peer_checkpoint(authority));
    authority.tick({8,0},{2,0});
    assert(peer.accept(local,"ok 2 "+practice_peer_checkpoint(authority))=="history 2");
    reject("history 2 8 0 0 2");
    reject("history 2 8 0 0 0");
    assert(!peer.accept(local,"history 2 8 0 2 0"));
    assert(peer.tick()==2 && local.checkpoint()==authority.checkpoint());

    PracticePeer away(local,PracticeSeat::away,2);
    assert(away.join_command()=="join away "+std::to_string(practice_configuration(local))+" report");
    assert(!away.accept(local,"ok 2 "+practice_peer_checkpoint(local)));
    assert(away.ready() && away.submit({2,2})=="input 3 2 2");

    PracticeRun recovered{PracticeMatch(5,1,latest_team_practice_rules,PracticeControllers::versus)};
    PracticePeer reconnect(recovered,PracticeSeat::away,0);
    const auto committed=authority.checkpoint();
    assert(reconnect.accept(recovered,"ok 2 "+practice_peer_checkpoint(authority))=="history 1");
    assert(reconnect.accept(recovered,"history 1 128 128 0 0")=="history 2");
    assert(recovered.checkpoint()==original && reconnect.tick()==0);
    bool inconsistent=false;
    try {reconnect.accept(recovered,"history 2 8 0 0 0");}
    catch(const std::runtime_error&) {inconsistent=true;}
    assert(inconsistent && recovered.checkpoint()==original && reconnect.tick()==0);
    assert(reconnect.accept(recovered,"history 2 8 0 2 0")=="state");
    assert(recovered.checkpoint()==committed && reconnect.tick()==2 && !reconnect.ready());
    assert(!reconnect.accept(recovered,"ok 2 "+practice_peer_checkpoint(authority)) && reconnect.ready());

    // A previously staged input can commit just as the same seat reconnects.
    assert(reconnect.submit({0,0})=="input 3 0 0");
    assert(reconnect.accept(recovered,"error sequence 4")=="state");
    authority.tick({1,0},{8,0});
    assert(reconnect.accept(recovered,"ok 3 "+practice_peer_checkpoint(authority))=="history 3");
    assert(reconnect.accept(recovered,"history 3 1 0 8 0")=="state");
    assert(reconnect.tick()==3 && recovered.checkpoint()==authority.checkpoint());
    assert(!reconnect.accept(recovered,"ok 3 "+practice_peer_checkpoint(authority)) && reconnect.ready());
    assert(reconnect.submit({128,128})=="input 4 128 128");
    assert(!reconnect.accept(recovered,"error duplicate") && reconnect.waiting_for_input());
    authority.tick({2,0},{4,0});
    assert(reconnect.poll_state()=="state");
    assert(reconnect.accept(recovered,"ok 4 "+practice_peer_checkpoint(authority))=="history 4");
    assert(!reconnect.accept(recovered,"history 4 2 0 4 0"));
    assert(reconnect.ready() && recovered.checkpoint()==authority.checkpoint());
    assert(reconnect.submit({0,0})=="input 5 128 128");

    PracticeRun batch_start{PracticeMatch(5,1,latest_team_practice_rules,PracticeControllers::versus)};
    auto batch_target=batch_start;
    std::string samples;
    for(unsigned number=1;number<=36;++number) {
        batch_target.tick(number==1 ? ClientButtonSample{128,128} : ClientButtonSample{});
        if(number<=32)samples+=number==1 ? " 128 128 0 0" : " 0 0 0 0";
    }
    const auto batch_report=practice_peer_checkpoint(batch_target);
    const auto batch_initial=practice_peer_checkpoint(batch_start);
    PracticePeer batch(batch_start,PracticeSeat::home,0);
    assert(batch.accept(batch_start,"ok 36 "+batch_report)=="recent 1 32");
    assert(batch.accept(batch_start,"recent 1 32"+samples)=="recent 33 4");
    for(const auto* invalid:{"recent 33 4 0 0 0 0", "recent 34 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0",
                            "recent 33 4 0 0 0 0 0 0 0 0 0 0 0 0 16 0 0 0",
                            "recent 33 4 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0",
                            "recent 33 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 extra"}) {
        bool rejected=false;
        try {batch.accept(batch_start,invalid);}
        catch(const std::runtime_error&) {rejected=true;}
        assert(rejected && batch.tick()==0 && practice_peer_checkpoint(batch_start)==batch_initial);
    }
    assert(batch.accept(batch_start,"recent 33 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0")=="state");
    assert(batch.tick()==36 && practice_peer_checkpoint(batch_start)==batch_report);

    PracticeRun old_host{PracticeMatch(5,1,latest_team_practice_rules,PracticeControllers::versus)};
    PracticePeer fallback(old_host,PracticeSeat::home,0);
    assert(fallback.accept(old_host,"ok 36 "+batch_report)=="recent 1 32");
    assert(fallback.accept(old_host,"error malformed")=="history 1");
    assert(fallback.accept(old_host,"history 1 128 128 0 0")=="history 2");
    for(unsigned number=2;number<=36;++number) {
        const auto reply=fallback.accept(old_host,"history "+std::to_string(number)+" 0 0 0 0");
        assert(reply==(number==36 ? "state" : "history "+std::to_string(number+1)));
    }
    assert(fallback.tick()==36 && practice_peer_checkpoint(old_host)==batch_report);

    PracticeRun dropped{PracticeMatch(5,1,latest_team_practice_rules,PracticeControllers::versus)};
    PracticePeer retry(dropped,PracticeSeat::home,0);
    assert(!retry.accept(dropped,"ok 0 "+original_report));
    assert(retry.submit({128,128})=="input 1 128 128");
    assert(retry.rejoin_command()==retry.join_command());
    assert(retry.accept(dropped,"ok 0 "+original_report)=="input 1 128 128");

    auto confirmed_after_drop=dropped;
    confirmed_after_drop.tick({128,128},{});
    const auto dropped_result=practice_peer_checkpoint(confirmed_after_drop);
    assert(retry.rejoin_command()==retry.join_command());
    assert(retry.accept(dropped,"ok 1 "+dropped_result)=="history 1");
    assert(retry.accept(dropped,"history 1 128 128 0 0")=="state");
    assert(!retry.accept(dropped,"ok 1 "+dropped_result));
    assert(retry.submit({0,0})=="input 2 0 0");

    auto next=confirmed_after_drop;
    next.tick({}, {2,0});
    const auto next_report=practice_peer_checkpoint(next);
    for(const auto& invalid:{"confirmed 3 0 0 2 0 "+next_report,
                             "confirmed 2 0 0 0 2 "+next_report,
                             "confirmed 2 128 0 2 0 "+next_report,
                             "confirmed 2 0 0 2 0 "+dropped_result}) {
        bool rejected=false;
        try {retry.accept(dropped,invalid);}
        catch(const std::runtime_error&) {rejected=true;}
        assert(rejected && retry.tick()==1 && practice_peer_checkpoint(dropped)==dropped_result);
    }
    assert(!retry.accept(dropped,"confirmed 2 0 0 2 0 "+next_report));
    assert(retry.ready() && retry.tick()==2 && practice_peer_checkpoint(dropped)==next_report);
}
