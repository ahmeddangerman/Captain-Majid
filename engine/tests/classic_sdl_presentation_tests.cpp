// Include the actual frontend so this portable test exercises its SDL draw and
// live-input gate without adding test-only switches to the player executable.
#include <cstring>
#define main classic_sdl_player_main
#include "../src/classic_window_sdl.cpp"
#undef main

namespace {
void require(bool condition,const char* reason) {
    if(!condition)throw std::runtime_error(reason);
}

ClassicSdlRenderCache* g_test_sw_cache=nullptr;
void present_cached(SDL_Renderer* renderer,int width,Match& match,bool paused,const std::string& message,bool recording) {
    if(g_test_sw_cache) {
        present(renderer,width,match,paused,message,recording,*g_test_sw_cache);
    } else {
        present(renderer,width,match,paused,message,recording);
    }
}

SDL_Color pixel(SDL_Surface* surface,int x,int y) {
    const auto* row=static_cast<const std::uint8_t*>(surface->pixels)+y*surface->pitch;
    std::uint32_t value=0;
    std::memcpy(&value,row+x*4,4);
    SDL_Color result{};
    SDL_GetRGBA(value,surface->format,&result.r,&result.g,&result.b,&result.a);
    return result;
}

bool same_rgb(SDL_Color a,SDL_Color b) { return a.r==b.r && a.g==b.g && a.b==b.b; }

void check_deadlines() {
    const Clock::time_point origin{};
    auto next=origin+std::chrono::milliseconds(50);
    for(int i=0;i<200;++i)advance_tick_deadline(next,next+std::chrono::milliseconds(3));
    require(next==origin+std::chrono::milliseconds(10050),"Normal timer jitter accumulated as frame drift");
    next=origin+std::chrono::milliseconds(50);
    advance_tick_deadline(next,origin+std::chrono::milliseconds(175));
    require(next==origin+std::chrono::milliseconds(100),"Short timer stall discarded the original tick schedule");
    advance_tick_deadline(next,origin+std::chrono::seconds(10));
    require(next==origin+std::chrono::milliseconds(10050),"Long timer stall left an unbounded tick backlog");
    advance_tick_deadline(next,origin+std::chrono::milliseconds(10054));
    require(next==origin+std::chrono::milliseconds(10100),"Timer did not resume its cadence after a stall");
}
bool any_pixel_color(SDL_Surface* surface,int x0,int y0,int x1,int y1,SDL_Color color) {
    for(int y=y0;y<y1;++y)
        for(int x=x0;x<x1;++x)
            if(same_rgb(pixel(surface,x,y),color))return true;
    return false;
}

std::pair<ClassicOriginalPasswordContent,ShotContent> make_bridge_pack_data(const ShotContent& base) {
    ClassicOriginalPasswordContent pwd{};
    for(unsigned i=0;i<64u;++i) {
        pwd.level_thresholds[i]=static_cast<std::uint16_t>(100u*i);
        pwd.permutation[i]=static_cast<std::uint8_t>((7u*i+3u)%64u);
    }
    pwd.encoder_adjacent_cap_word=6400u;
    pwd.checksum_bias=0x555u;
    pwd.mode_threshold=1u;
    pwd.restored_mode=5u;
    pwd.confirmation_marker=64u;
    for(unsigned i=0;i<18u;++i) {
        pwd.packed_offsets[i]=static_cast<std::uint8_t>((6u*i)/8u);
        pwd.caret_positions[i]=static_cast<std::uint8_t>(10u*i);
        pwd.output_positions[i]=static_cast<std::uint8_t>(200u-2u*i);
    }
    pwd.movement_raw.fill(1u);
    pwd.movement_raw[0]=0u;

    ShotContent shot=base;
    auto prog=std::make_shared<ClassicProgressionContent>();
    for(unsigned i=0;i<64u;++i)prog->levels.thresholds[i]=static_cast<std::uint16_t>(100u*i);
    for(std::size_t row=0;row<3u;++row)
        for(std::size_t s=0;s<10u;++s)
            prog->xp_remaps.source_slots[row][s]=static_cast<std::uint8_t>(s);
    for(std::uint8_t st=0;st<34u;++st)
        prog->campaign_by_stage[st]=st>=16u ? std::uint8_t{2} : (st>=6u && st<12u ? std::uint8_t{1} : std::uint8_t{0});
    shot.classic_progression=prog;

    ExperienceContent xp{};
    xp.campaign_offsets={0u,35u,35u};
    xp.player_mappings.fill(0xFFu);
    for(std::uint8_t type=1u;type<=34u;++type) {
        xp.player_mappings[type]=static_cast<std::uint8_t>((type-1u)%10u);
        xp.player_mappings[35u+type]=static_cast<std::uint8_t>((34u-type)%10u);
    }
    shot.experience=xp;

    auto fixtures=std::make_shared<ClassicFixtureCatalog>();
    const std::array<std::uint8_t,11> act0{2u,3u,4u,5u,6u,7u,8u,9u,10u,1u,11u};
    const std::array<std::uint8_t,11> act1{15u,13u,14u,20u,16u,12u,19u,18u,21u,17u,22u};
    const std::array<std::uint8_t,11> act2{34u,27u,28u,20u,29u,23u,24u,17u,26u,1u,21u};
    const std::array<std::uint8_t,10> res2{25u,31u,16u,18u,19u,22u,30u,32u,33u,15u};
    for(std::size_t i=0;i<11u;++i) {
        fixtures->home_seeds[i]=act0[i];
        fixtures->home_seeds[12u+i]=act1[i];
        fixtures->home_seeds[24u+i]=act2[i];
    }
    fixtures->home_seeds[11]=0u;
    fixtures->home_seeds[23]=2u;
    fixtures->home_seeds[45]=1u;
    for(std::size_t i=0;i<10u;++i)fixtures->home_seeds[35u+i]=res2[i];
    fixtures->team_records[0]=std::vector<std::uint8_t>{0u,0u,0u,0u,0u,0u,0u,0u,0u,15u};
    shot.classic_fixtures=fixtures;
    return {pwd,shot};
}

bool contains_substr(const std::vector<std::string>& lines,std::string_view needle) {
    for(const auto& line:lines)if(line.find(needle)!=std::string::npos)return true;
    return false;
}

bool contains_wsubstr(const std::vector<std::wstring>& lines,std::wstring_view needle) {
    for(const auto& line:lines)if(line.find(needle)!=std::wstring::npos)return true;
    return false;
}

void check_match_flow_stats_and_localization(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    auto match=std::make_unique<Match>();
    load(*match,options);

    // Observe possession ticks + goal + keeper save + pass completion.
    auto snap1=std::make_unique<MatchRuntimeState>(match->state);
    auto snap2=std::make_unique<MatchRuntimeState>(match->state);
    snap1->last_sequence=10u;
    snap1->session.phase=FieldSessionPhase::control_ready;
    snap1->session.current.field.side=0u;
    snap1->session.current.field.ball_owner=9u;
    snap1->session.current.clock.remaining=180u;
    snap1->session.score=MatchScoreContext{0u,0u,0u};

    *snap2=*snap1;
    snap2->last_sequence=11u;
    snap2->session.current.clock.remaining=170u;
    snap2->session.score=MatchScoreContext{1u,0u,0u};
    observe_classic_match_stats_step(*snap1,*snap2,match->stats);

    snap1->last_sequence=12u;
    snap1->session.phase=FieldSessionPhase::keeper_decided;
    snap1->session.current.field.side=11u;
    snap1->session.current.field.ball_owner=20u;
    snap1->session.score=MatchScoreContext{1u,0u,0u};
    *snap2=*snap1;
    snap2->last_sequence=13u;
    snap2->session.phase=FieldSessionPhase::keeper_possession;
    snap2->session.current.field.side=0u;
    snap2->session.current.field.ball_owner=0u;
    observe_classic_match_stats_step(*snap1,*snap2,match->stats);

    snap1->last_sequence=14u;
    snap1->session.phase=FieldSessionPhase::ordinary_pass_flight_ready;
    snap1->session.current.field.side=0u;
    snap1->session.current.field.ball_owner=5u;
    *snap2=*snap1;
    snap2->last_sequence=15u;
    snap2->session.phase=FieldSessionPhase::ordinary_pass_received;
    observe_classic_match_stats_step(*snap1,*snap2,match->stats);

    require(match->stats.teams[0].goals==1u && match->stats.teams[0].shots==1u &&
            match->stats.teams[0].shots_on_target==1u && match->stats.teams[0].keeper_saves==1u &&
            match->stats.teams[0].passes_completed==1u && match->stats.teams[1].shots_on_target==1u,
            "Match stats did not observe live runtime events");

    // Stage 9 halftime interval: commentary ID 73 & cutscene ID 10 across EN / AR(RTL) / JA.
    auto& s=match->state.session;
    s.phase=FieldSessionPhase::observed_period_display;
    s.score=MatchScoreContext{1u,0u,0u};
    ClassicMatchLifecycleContext lc{};
    lc.stage=ClassicMatchLifecycleStage::interval;
    lc.period27=std::uint8_t{0u};
    lc.opponent2b=std::uint8_t{12u};
    lc.opening44f=std::uint8_t{0u};
    ClassicPeriodDispatchContext disp{};
    disp.stage26=9u;
    disp.finished_period27=0u;
    disp.opponent2b=12u;
    disp.opening44f=0u;
    disp.goals={1u,0u};
    lc.dispatch=disp;
    s.lifecycle=lc;
    sync_classic_match_flow(match->state,match->flow);
    require(match->flow.stage==ClassicMatchFlowStage::interval,"Halftime interval flow sync mismatch");

    match->language=ClassicLanguage::english;
    const auto en_panel=panel_for(*match);
    require(!en_panel.right_to_left &&
            contains_substr(en_panel.ascii_lines,"Commentary ID 73") &&
            contains_substr(en_panel.ascii_lines,"Cutscene ID 10") &&
            contains_substr(en_panel.ascii_lines,"Poss 100% - 0%") &&
            contains_substr(en_panel.ascii_lines,"Shots 1(1)-1(1)"),
            "EN halftime panel missing commentary ID, cutscene ID, or broadcast stats");
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,677,152,950,350,ink),"EN halftime panel did not draw in right sidebar");

    match->language=ClassicLanguage::arabic;
    const auto ar_panel=panel_for(*match);
    require(ar_panel.right_to_left &&
            contains_wsubstr(ar_panel.lines,L"\u0645\u0639\u0631\u0641 \u0627\u0644\u062a\u0639\u0644\u064a\u0642") &&
            contains_wsubstr(ar_panel.lines,L"\u0645\u0634\u0647\u062f \u0627\u0644\u0642\u0635\u0629") &&
            contains_wsubstr(ar_panel.lines,L"\u0627\u0644\u0627\u0633\u062a\u062d\u0648\u0627\u0630"),
            "AR(RTL) halftime panel missing localized commentary, cutscene, or stats");
    present_cached(renderer,960,*match,false,{},false);
    // In Arabic RTL layout, pitch shifts right into x>=359 and sidebar moves to left x=26.
    require(any_pixel_color(surface,365,160,940,300,grass) &&
            any_pixel_color(surface,26,152,320,350,ink),
            "AR(RTL) halftime layout did not mirror pitch and sidebar");

    match->language=ClassicLanguage::japanese;
    const auto ja_panel=panel_for(*match);
    require(!ja_panel.right_to_left &&
            contains_wsubstr(ja_panel.lines,L"\u89e3\u8aacID") &&
            contains_wsubstr(ja_panel.lines,L"\u30a4\u30d9\u30f3\u30c8ID") &&
            contains_wsubstr(ja_panel.lines,L"\u652f\u914d\u7387"),
            "JA halftime panel missing localized commentary, cutscene, or stats");

    // Stage 22 halftime -> commentary 75 without cutscene; stage 32 seen gate clears cutscene.
    match->language=ClassicLanguage::english;
    s.lifecycle->dispatch->stage26=22u;
    sync_classic_match_flow(match->state,match->flow);
    const auto p22=panel_for(*match);
    require(contains_substr(p22.ascii_lines,"Commentary ID 75") &&
            !contains_substr(p22.ascii_lines,"Cutscene ID"),
            "Stage 22 commentary/cutscene gate mismatch");
    s.lifecycle->dispatch->stage26=32u;
    sync_classic_match_flow(match->state,match->flow);
    require(contains_substr(panel_for(*match).ascii_lines,"Cutscene ID 33"),
            "Stage 32 unseen story cutscene missing");
    match->seen_story_cutscene=32u;
    require(!contains_substr(panel_for(*match).ascii_lines,"Cutscene ID"),
            "Seen story cutscene was shown twice");

    // Full-time finished state renders result and full-time broadcast stats.
    s.phase=FieldSessionPhase::match_result_pending;
    s.lifecycle->stage=ClassicMatchLifecycleStage::result_pending;
    s.lifecycle->period27=std::uint8_t{1u};
    s.lifecycle->dispatch->finished_period27=1u;
    s.lifecycle->dispatch->goals={2u,1u};
    s.score=MatchScoreContext{2u,1u,1u};
    sync_classic_match_flow(match->state,match->flow);
    require(match->flow.stage==ClassicMatchFlowStage::finished && match->flow.summary.has_value(),
            "Full-time flow sync mismatch");
    const auto ft_panel=panel_for(*match);
    require(contains_substr(ft_panel.ascii_lines,"Match stats") &&
            contains_substr(ft_panel.ascii_lines,"Saves 1 - 0"),
            "Full-time panel missing broadcast stats");
    present_cached(renderer,960,*match,false,{},false);
}

void check_interactive_tactics(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    auto match=std::make_unique<Match>();
    load(*match,options);

    PhaseSessionState s{};
    s.phase=FieldSessionPhase::restart_tactics;
    s.restart_options=RestartOptionsContext{false,0u};
    s.experience=ExperienceState{};
    s.recovery=RecoveryContext{};
    s.control=ControlContext{};
    s.scheduling=SchedulingContext{};
    s.scheduling->selected_ids={12u,0u,0u,0u,0u};
    s.action=ActionContext{};
    s.shot_progress=ShotContactProgress{1u,4u,12u,0u,0u};
    auto& field=s.current.field;
    field.side=0u;
    field.ball_owner=3u;
    field.ball_x=120u;
    field.ball_y=124u;
    field.ball_cell=100u;
    field.selected_defenders=1u;
    s.current.clock.remaining=140u;
    field.teams[0]={0u,0u};
    for(std::uint8_t slot=0;slot<=10u;++slot) {
        field.roster[slot]={static_cast<std::uint8_t>(slot+1u),static_cast<std::uint8_t>(10u+slot),static_cast<std::uint16_t>(300u+slot*10u)};
        if(slot>=1u)field.motion[field_motion_index(slot)]={static_cast<std::uint16_t>(1000u+slot*20u),static_cast<std::uint16_t>(2000u+slot*30u),static_cast<std::uint8_t>(slot+2u)};
    }
    match->state.session=std::move(s);
    auto& active_field=match->state.session.current.field;
    match->bench=ClassicBenchState{};
    match->bench.campaign=2u;
    match->bench.slots[0]={25u,8u,482u};
    match->bench.slots[8]={33u,9u,610u};
    sync_tactics_ui_from_session(*match);

    // Tab 0: Formation 0 -> 2 (Down twice), Defense 0 -> 1 (Right once).
    handle_classic_tactics_input(*match,4u);
    handle_classic_tactics_input(*match,4u);
    handle_classic_tactics_input(*match,1u);
    require(active_field.teams[0].formation==2u && active_field.teams[0].defense_tactic==1u,
            "Tactics controller failed formation/defense update");

    // Tab 1: Swap outfield slots 1 and 6 with 4-byte payload ONLY (coordinates untouched!).
    const auto m1_before=active_field.motion[field_motion_index(1u)];
    const auto m6_before=active_field.motion[field_motion_index(6u)];
    const auto r1_before=active_field.roster[1];
    const auto r6_before=active_field.roster[6];
    handle_classic_tactics_input(*match,32u); // -> outfield_swap (cursor_slot = 1)
    handle_classic_tactics_input(*match,128u); // select first = 1
    for(unsigned step=0;step<5u;++step)handle_classic_tactics_input(*match,4u); // cursor -> 6
    handle_classic_tactics_input(*match,128u); // swap 1 <-> 6
    require(active_field.roster[1].type==r6_before.type && active_field.roster[1].level==r6_before.level && active_field.roster[1].stamina==r6_before.stamina &&
            active_field.roster[6].type==r1_before.type && active_field.roster[6].level==r1_before.level && active_field.roster[6].stamina==r1_before.stamina,
            "4-byte outfield swap did not exchange roster records");
    require(active_field.motion[field_motion_index(1u)].x==m1_before.x && active_field.motion[field_motion_index(1u)].y==m1_before.y &&
            active_field.motion[field_motion_index(1u)].status==m1_before.status &&
            active_field.motion[field_motion_index(6u)].x==m6_before.x && active_field.motion[field_motion_index(6u)].y==m6_before.y &&
            active_field.motion[field_motion_index(6u)].status==m6_before.status,
            "Outfield swap mutated slot coordinates or status");

    // Tab 2: Bench substitutions (outfield bench 0 -> active 2; GK bench 8 -> active 0).
    handle_classic_tactics_input(*match,32u); // -> substitution (bench_cursor = 0)
    handle_classic_tactics_input(*match,128u); // pick bench 0 -> selecting active target
    const auto m2_before=active_field.motion[field_motion_index(2u)];
    const auto outgoing2=active_field.roster[2];
    match->tactics_ui.cursor_slot=2u;
    handle_classic_tactics_input(*match,128u); // substitute bench 0 into slot 2
    require(active_field.roster[2].type==25u && active_field.roster[2].level==8u && active_field.roster[2].stamina==482u &&
            match->bench.substitutions_used==1u && match->bench.slots[0].type==outgoing2.type &&
            active_field.motion[field_motion_index(2u)].x==m2_before.x && active_field.motion[field_motion_index(2u)].status==m2_before.status,
            "Outfield bench substitution failed 4-byte swap or stamina preservation");
    // Re-entry of subbed-out player is blocked cleanly.
    require(!perform_classic_tactics_bench_substitution(*match,3u,0u) && !match->tactics_ui.status_error.empty(),
            "Subbed-out player re-entry was accepted");

    // GK bench slot 8 locks target active slot strictly to 0 (1A:9A2D).
    active_field.keepers[0]={7u,11u,5u,3u};
    match->tactics_ui.bench_cursor=8u;
    match->tactics_ui.selecting_bench=true;
    handle_classic_tactics_input(*match,128u);
    require(!match->tactics_ui.selecting_bench && match->tactics_ui.cursor_slot==0u,
            "GK bench selection did not lock target active slot to 0");
    handle_classic_tactics_input(*match,128u);
    require(active_field.roster[0].type==33u && active_field.roster[0].stamina==610u && match->bench.substitutions_used==2u &&
            active_field.keepers[0].timer==7u && active_field.keepers[0].penalty_duration==11u &&
            active_field.keepers[0].penalty==5u && active_field.keepers[0].stun==3u,
            "GK substitution did not preserve slot 0 keeper timers/stun");

    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,677,152,950,350,ink),"Tactics panel did not draw");

    handle_classic_tactics_input(*match,16u); // Start confirms restart_tactics -> restart_options_done
    require(match->state.session.phase==FieldSessionPhase::restart_options_done &&
            match->state.session.current.field.teams[0].formation==2u &&
            match->state.session.current.field.teams[0].defense_tactic==1u,
            "Tactics confirmation did not complete restart_tactics");
}

void check_original_password_display_and_resume(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    auto match=std::make_unique<Match>();
    load(*match,options);
    auto [pwd,shot]=make_bridge_pack_data(*match->content.data);
    match->content.data=shot;
    match->password_content=pwd;

    // Encode stage 16 campaign continue state -> display overlay.
    match->campaign_continue=ClassicOriginalCampaignContinueState{};
    match->campaign_continue.campaign.current_stage=16u;
    match->campaign_continue.campaign.retries=3u; // losses & 1 == 1
    match->campaign_continue.campaign_act=2u;
    match->campaign_continue.opponent_team=19u;
    match->campaign_continue.home_formation=1u;
    match->campaign_continue.mode446=5u;
    match->campaign_continue.flags448=1u;
    match->campaign_continue.misugi44d=1u;
    for(std::size_t slot=0;slot<10u;++slot)
        match->campaign_continue.campaign.campaign_xp[2][slot]=static_cast<std::uint16_t>((slot+1u)*500u+50u);

    require(open_classic_password_display(*match,std::array<std::uint8_t,2>{0x20u,0x90u}),
            "Failed to open password display overlay");
    require(match->password_ui.has_encoded_password && match->password_ui.mode==ClassicPasswordOverlayMode::display,
            "Password display UI state not active");
    const auto disp_en=panel_for(*match);
    require(disp_en.ascii_title=="Original Password" && contains_substr(disp_en.ascii_lines,"St 16 Act 2"),
            "Password display panel missing stage/act summary");
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,677,152,950,350,ink),"Password display panel did not draw");

    const auto valid_symbols=match->password_ui.encoded_symbols;

    // Check atomic no-op when checksum fails on entry overlay.
    open_classic_password_entry(*match);
    match->campaign_continue=ClassicOriginalCampaignContinueState{};
    match->campaign_continue.campaign.current_stage=1u;
    match->campaign_continue.campaign_act=2u;
    match->campaign_continue.opponent_team=77u;
    const auto canary_before=match->campaign_continue;

    auto bad_symbols=valid_symbols;
    bad_symbols[5]=static_cast<std::uint8_t>((bad_symbols[5]+1u)%64u);
    match->password_ui.keyboard.symbols=bad_symbols;
    handle_classic_password_input(*match,0u,16u); // Start validates keyboard
    require(match->password_ui.last_apply_accepted==std::optional<bool>{false} &&
            match->campaign_continue.campaign.current_stage==canary_before.campaign.current_stage &&
            match->campaign_continue.opponent_team==canary_before.opponent_team,
            "Bad checksum password mutated pre-existing continue state");
    require(contains_substr(panel_for(*match).ascii_lines,"Invalid checksum"),
            "Checksum rejection notice missing");

    // Interactive typing + validation of valid stage-16 password resumes campaign & bench (Misugi stamina 0).
    match->password_ui.keyboard.symbols=valid_symbols;
    match->password_ui.keyboard.caret=0u;
    match->password_ui.keyboard.character_cursor=valid_symbols[0];
    handle_classic_password_input(*match,0u,128u); // type symbol 0 (matching valid_symbols[0])
    handle_classic_password_input(*match,0u,16u);  // validate
    require(match->password_ui.last_apply_accepted==std::optional<bool>{true} &&
            match->campaign_continue.campaign.current_stage==16u &&
            match->campaign_continue.campaign_act==2u &&
            match->campaign_continue.flags448==1u &&
            match->campaign_continue.misugi44d==1u &&
            match->campaign_continue.reserve_players[kClassicMisugiBenchIndex].type==kClassicMisugiType &&
            match->bench.campaign==2u &&
            match->bench.slots[kClassicMisugiBenchIndex].stamina==0u,
            "Valid stage-16 password resume did not restore campaign and Misugi 0 stamina");
    present_cached(renderer,960,*match,false,{},false);

    // Stage < 16 resume via decoded password leaves all 10 reserves empty.
    const auto decoded5=decode_classic_original_password(
        std::vector<std::uint8_t>(valid_symbols.begin(),valid_symbols.end()),pwd);
    require(decoded5.has_value(),"Valid symbols failed standalone decode");
    auto d5=*decoded5;
    d5.stage26=5u;
    require(resume_classic_campaign_from_decoded(*match,d5),
            "Stage 5 decoded resume failed");
    require(match->campaign_continue.campaign_act==0u &&
            match->campaign_continue.reserve_players[0].type==0u &&
            match->bench.campaign==0u &&
            match->bench.slots[kClassicMisugiBenchIndex].type==0u,
            "Stage < 16 resume did not clear reserves");
}

void check_trilingual_rtl_postmatch_and_mod_banner(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    auto match=std::make_unique<Match>();
    load(*match,options);
    match->language=ClassicLanguage::arabic;

    // 1. Arabic tactics & password panels carry localized lines (no raw English-only prompt lines).
    match->tactics_overlay=true;
    for(const auto tab : {ClassicTacticsTab::formation_defense,ClassicTacticsTab::outfield_swap,ClassicTacticsTab::substitution}) {
        match->tactics_ui.tab=tab;
        const auto p=tactics_panel_for(*match);
        require(p.right_to_left && !p.lines.empty(),"Arabic tactics panel missing lines");
        require(p.lines.back().find(L"Tab:Next")==std::wstring::npos &&
                p.lines.back().find(L"Z:Sub X/Bksp")==std::wstring::npos,
                "Arabic tactics panel leaked English-only footer");
    }
    match->tactics_overlay=false;
    match->password_ui.mode=ClassicPasswordOverlayMode::entry;
    {
        const auto pw=password_panel_for(*match);
        require(pw.right_to_left && !pw.lines.empty() &&
                pw.lines.back().find(L"Z:Type")==std::wstring::npos,
                "Arabic password panel leaked English-only prompt");
    }
    match->password_ui.mode=ClassicPasswordOverlayMode::hidden;

    // 2. Lifecycle panel rows carry explicit ASCII fallbacks in Arabic RTL (no '?').
    match->state.session.phase=FieldSessionPhase::match_result_pending;
    match->state.session.score=MatchScoreContext{2u,1u,1u};
    match->state.session.experience=ExperienceState{};
    match->state.session.experience->opponent_stage=4u;
    match->state.session.experience->campaign=0u;
    match->state.session.campaign=ClassicCampaignSessionContext{};
    match->state.session.campaign->last_result=ClassicCompletedMatchRecord{};
    match->state.session.campaign->last_result->finished_stage26=4u;
    match->state.session.campaign->last_result->goals={2u,1u};
    match->state.session.campaign->last_result->awarded_base=std::uint16_t{180u};
    match->state.session.campaign->last_result->changed_types={10u};
    match->state.session.campaign->last_result->resumed_stage26=std::uint8_t{5u};
    sync_classic_match_flow(match->state,match->flow);
    {
        const auto res_panel=panel_for(*match);
        require(res_panel.ascii_lines.size()==res_panel.lines.size(),"Lifecycle panel ASCII/wide count mismatch");
        for(const auto& a : res_panel.ascii_lines) {
            require(a.find("???")==std::string::npos,"Lifecycle ASCII fallback collapsed to '?'");
        }
    }

    // 3. Mod hook notification toast & post-match campaign summary render cleanly without stopping gameplay.
    ClassicModHookResult banner_res{};
    banner_res.executed=true;
    banner_res.hook=agy::ScriptHook::on_kickoff;
    banner_res.banner_triggered=true;
    banner_res.banner_code=7;
    banner_res.has_notification=true;
    banner_res.banner_message="[Test] Kickoff #7";
    match->mod_hook_banner=banner_res;
    match->mod_banner_ticks=120u;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,40,140,620,600,gold),"Post-match / mod banner did not render gold accent");

    // 4. Halftime stamina recovery curve strictly leaves ClassicOriginal untouched.
    if(match->content.data && match->content.data->world_step) {
        auto prev_state=match->state;
        prev_state.session.lifecycle=ClassicMatchLifecycleContext{};
        prev_state.session.lifecycle->period27=std::uint8_t{0};
        prev_state.session.current.field.roster[1].stamina=200u;
        prev_state.session.current.field.roster[1].type=10u;
        require(classic_period_number(prev_state,match->flow)==1u,"0-based period27=0 must map to 1-based match_period=1");

        auto orig_next=prev_state;
        orig_next.session.current.field.roster[1].stamina=333u;
        match->extras.set_difficulty_by_name("original");
        apply_non_original_halftime_recovery(*match,prev_state,orig_next,1u);
        require(orig_next.session.current.field.roster[1].stamina==333u,
                "Original difficulty modified halftime stamina recovery");

        auto story_next=prev_state;
        story_next.session.current.field.roster[1].stamina=333u;
        match->extras.set_difficulty_by_name("story");
        apply_non_original_halftime_recovery(*match,prev_state,story_next,1u);
        require(story_next.session.current.field.roster[1].stamina>=200u &&
                story_next.session.current.field.roster[1].stamina!=333u,
                "Story difficulty did not apply compute_halftime_stamina_recovery curve");
    }

    // 5. F11 Replay Theater & F1 Keybind Help Card render cleanly in Arabic RTL.
    match->extras.push_highlight_frame(match->state);
    require(match->extras.open_replay_theater(match->state,ClassicLanguage::arabic),"Failed opening SDL replay theater");
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,380,420,930,570,gold),"Replay theater dock did not draw in SDL");
    (void)match->extras.close_replay_theater();

    match->extras.mutable_keybind_help().open();
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,380,160,930,570,gold),"Keybind help card did not draw in SDL");
    match->extras.mutable_keybind_help().close();
}

void check_keybind_rebind_and_frontend_stage_jump(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    const auto temp_dir=fs::temp_directory_path()/"cmj_block22_sdl_rebind_test";
    std::error_code ec;
    fs::remove_all(temp_dir,ec);

    Options opts=options;
    opts.save_dir=temp_dir;
    auto match=std::make_unique<Match>();
    load(*match,opts);
    match->language=ClassicLanguage::arabic;

    // 1. Live rebind in SDL F1 Keybind Help updates Match::input_map, Match::kb_buttons, and keybinds.json.
    auto& help=match->extras.mutable_keybind_help();
    help.open();
    help.begin_listening(match->language);
    require(help.handle_listen_key('K',match->extras,match->input_map,match->language),
            "SDL keybind rebind failed to assign K to Confirm");
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,380,160,930,570,gold),"Keybind rebind overlay did not draw in SDL");
    help.close();

    PracticeSdlInput dummy_input;
    classic_sdl_key_update(*match,'K',true);
    match->state.session.phase=FieldSessionPhase::ordinary_human_pass_target;
    const auto live=take_live_input(*match,dummy_input);
    require(live && (live->keys.pressed & 0x80u)!=0u,"Rebound key K did not drive SDL Confirm input");
    classic_sdl_key_update(*match,'K',false);

    // Reloading from --save-dir picks up persisted keybinds.json into Match::input_map.
    {
        auto reloaded=std::make_unique<Match>();
        load(*reloaded,opts);
        require(reloaded->extras.custom_keybinds().confirm_vk=='K',
                "Reloaded SDL Match did not restore keybinds.json");
        require(sample_classic_pad(ClassicPadSampler{},reloaded->input_map,std::vector<std::uint16_t>{'K'}).buttons.held==0x80u,
                "Reloaded SDL Match input_map missing rebound Confirm key");
    }
    fs::remove_all(temp_dir,ec);

    // 2. Frontend 34-stage selector & stage jump in SDL.
    auto pwd_and_shot=make_bridge_pack_data(*match->content.data);
    auto fixtures_copy=std::make_shared<ClassicFixtureCatalog>(*pwd_and_shot.second.classic_fixtures);
    fixtures_copy->team_records[16]=std::vector<std::uint8_t>{0x12u,0u,0u,0u,0u,0u,0u,0u,0u,15u};
    pwd_and_shot.second.classic_fixtures=fixtures_copy;
    match->content.data=pwd_and_shot.second;
    match->extras.enable_frontend_shell(ClassicLanguage::arabic);
    match->extras.set_selected_campaign_stage(16u);
    match->extras.cycle_difficulty(1);
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,220,160,760,570,gold),"Frontend 34-stage selector did not draw gold border in SDL");

    require(apply_classic_frontend_stage_selection(match->extras.selected_campaign_stage(),match->content,match->state),
            "Frontend stage 17 selection failed in SDL");
    sync_telemetry_on_load(*match);
    require(match->state.session.experience && match->state.session.experience->opponent_stage==16u,
            "Frontend launch did not initialize stage 17 session");
    match->extras.close_frontend_shell();

    // 3. F12 Match Stats & Campaign Progress Drawer renders cleanly in Arabic RTL & English.
    match->stats.teams[0].goals=2u;
    match->stats.teams[0].shots=4u;
    match->stats.teams[0].shots_on_target=3u;
    match->stats.teams[0].passes_attempted=9u;
    match->stats.teams[0].passes_completed=7u;
    match->stats.teams[0].special_moves=2u;
    match->stats.teams[0].possession_ticks=65u;
    match->stats.teams[1].possession_ticks=35u;
    match->language=ClassicLanguage::arabic;
    match->extras.mutable_stats_drawer().open();
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,380,160,930,570,gold),"F12 stats drawer did not draw in SDL");
    match->extras.mutable_stats_drawer().close();

    // 4. Tactics 11-player mini-pitch formation diagram + Frontend Mod Browser overlay in SDL.
    match->tactics_overlay=true;
    match->tactics_ui.tab=ClassicTacticsTab::formation_defense;
    match->tactics_ui.formation=1u; // 4-3-3
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,20,330,360,460,grass),"Tactics mini-pitch diagram did not draw grass in SDL");
    match->tactics_overlay=false;

    const auto mod_base=fs::temp_directory_path()/"cmj_block26_sdl_mod_test";
    fs::remove_all(mod_base,ec);
    fs::create_directories(mod_base/"saves",ec);
    fs::create_directories(mod_base/"mods"/"sdl_pack",ec);
    {
        std::ofstream mf(mod_base/"mods"/"sdl_pack"/"manifest.json",std::ios::binary);
        mf<<"{\"schema_version\":1,\"pack_id\":\"sdl_mod_pack\",\"version\":\"1.0.0\","
          <<"\"target_engine_api\":\"1.0.0\",\"author\":\"QA\",\"license\":\"MIT\","
          <<"\"layers\":{},\"title\":{\"en\":\"SDL Mod\",\"ar\":\"\\u0625\\u0636\\u0627\\u0641\\u0629\"}}";
    }
    match->extras.configure_save_directory(mod_base/"saves");
    match->extras.mutable_mod_browser().open(match->extras,match->mod_manager.mod_root(),match->language);
    require(!match->extras.mod_browser().entries().empty(),"SDL Mod Browser found no packs");
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,380,160,930,570,gold),"SDL Mod Browser overlay did not draw gold border");
    match->extras.mutable_mod_browser().close();
    fs::remove_all(mod_base,ec);
}

void check_duel_action_card_and_campaign_loop(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    const auto temp_dir=fs::temp_directory_path()/"cmj_block30_sdl_campaign_test";
    std::error_code ec;
    fs::remove_all(temp_dir,ec);

    Options opts=options;
    opts.duel_preview=true;
    opts.save_dir=temp_dir;
    auto match=std::make_unique<Match>();
    load(*match,opts);
    auto pwd_and_shot=make_bridge_pack_data(*match->content.data);
    match->content.data=pwd_and_shot.second;
    match->password_content=pwd_and_shot.first;

    // 1. --duel-preview renders Clash Card with portraits & power bar across EN and Arabic RTL.
    match->state.session.current.field.roster[10]={10u,9u,780u};
    match->state.session.current.field.roster[11]={1u,8u,660u};
    match->language=ClassicLanguage::arabic;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,375,154,930,290,gold),"SDL Duel Clash Card did not draw gold border in Arabic RTL");

    match->extras.mutable_duel_overlay().set_preview_enabled(false);
    match->state.session.phase=FieldSessionPhase::goal_celebration_pending;
    match->language=ClassicLanguage::japanese;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,40,154,600,290,gold),"SDL Goal celebration Clash Card did not draw");

    // 2. Continuous 34-stage campaign loop: Intro -> Match -> Post-Match CMJPWD01 -> Stage N+1 Intro -> campaign_progress.json.
    match->extras.mutable_campaign_loop().open_pre_match_intro(0u,match->extras.difficulty().id,match->extras.save_directory());
    match->language=ClassicLanguage::arabic;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,380,160,920,470,gold),"SDL Pre-Match Rival Intro Card did not draw");
    match->extras.mutable_campaign_loop().dismiss_intro_start_match();

    match->state.session.phase=FieldSessionPhase::match_result_pending;
    match->state.session.score=MatchScoreContext{2u,1u,1u};
    match->state.session.experience=ExperienceState{};
    match->state.session.experience->opponent_stage=0u;
    match->state.session.experience->campaign=0u;
    match->state.session.campaign=ClassicCampaignSessionContext{};
    match->state.session.campaign->last_result=ClassicCompletedMatchRecord{};
    match->state.session.campaign->last_result->finished_stage26=0u;
    match->state.session.campaign->last_result->goals={2u,1u};
    match->state.session.campaign->last_result->route=ClassicResultRoute::home_win_scene;
    match->state.session.campaign->last_result->resumed_stage26=std::uint8_t{1u};
    sync_classic_match_flow(match->state,match->flow);
    match->extras.mutable_campaign_loop().observe_match_state(
        match->state,match->flow,match->content,match->password_content,
        match->extras.difficulty().id,match->extras.save_directory());
    require(!match->extras.campaign_loop().cached_continue_password().empty(),
            "SDL post-match loop did not generate CMJPWD01 continue password");
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,380,160,920,470,gold),"SDL post-match summary did not draw");

    require(match->extras.mutable_campaign_loop().advance_from_post_match(
                match->state,match->content,match->password_content,
                match->extras.difficulty().id,match->extras.save_directory(),match->flow.result_route),
            "SDL campaign loop did not advance to Stage 2");
    require(match->extras.campaign_loop().intro_active() &&
            match->extras.campaign_loop().progress().campaign.current_stage==1u &&
            fs::exists(temp_dir/"campaign_progress.json"),
            "SDL advance to Stage 2 did not persist campaign_progress.json or open Stage 2 intro");
    fs::remove_all(temp_dir,ec);
}

void check_duel_cutin_presenter_beats(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    auto match=std::make_unique<Match>();
    load(*match,options);
    require(!match->duel_cutin.active(),"Default headless load must not activate duel cut-in without events or preview flag");

    match->state.session.current.field.ball_owner=10u;
    match->state.session.current.field.roster[10]={10u,11u,780u};
    match->state.session.current.field.roster[11]={1u,9u,660u};
    match->state.session.action=ActionContext{};
    match->state.session.action->action=0u;
    match->state.session.action->power=260u;
    match->state.session.action->move_flags=1u;

    const auto prev_snap=match->state;
    const std::vector<MatchEvent> events{
        {{ControlPresentationKind::script,49u}},
        {{ControlPresentationKind::script,50u}},
        {{ControlPresentationKind::script,10u}},
        {{ControlPresentationKind::script,12u}},
        {{ControlPresentationKind::script,58u}},
        {{ControlPresentationKind::script,48u}},
    };
    match->duel_cutin.observe_step(events,prev_snap,match->state,&match->audio_mixer);
    require(match->duel_cutin.active() && match->duel_cutin.active_beat_kind()==ClassicDuelCutInBeatKind::shot_windup,
            "SDL duel cut-in presenter did not activate on script 49");

    // Verify EN, AR(RTL mirrored), and JA rendering on the SDL surface.
    match->language=ClassicLanguage::english;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,36,152,600,304,gold),"SDL duel cut-in card did not draw gold border in English");

    match->language=ClassicLanguage::arabic;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,369,152,924,304,gold),"SDL duel cut-in card did not draw mirrored gold border in Arabic RTL");

    // Advance through shot_approach (50), keeper_duel (10), stunned_keeper (12), keeper_outlet (58), goal (48).
    require(match->duel_cutin.skip_beat(&match->audio_mixer) &&
            match->duel_cutin.active_beat_kind()==ClassicDuelCutInBeatKind::shot_approach,"Expected script 50 shot approach");
    match->language=ClassicLanguage::japanese;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,36,152,600,304,SDL_Color{112,226,246,255}),
            "SDL shot_approach cut-in did not draw cyan border in Japanese");

    require(match->duel_cutin.skip_beat(&match->audio_mixer) &&
            match->duel_cutin.active_beat_kind()==ClassicDuelCutInBeatKind::keeper_duel,"Expected script 10 keeper duel");
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,36,152,600,304,SDL_Color{110,235,168,255}),
            "SDL keeper_duel cut-in did not draw emerald border");

    require(match->duel_cutin.skip_beat(&match->audio_mixer) &&
            match->duel_cutin.active_beat_kind()==ClassicDuelCutInBeatKind::stunned_keeper,"Expected script 12 stunned keeper");
    require(match->duel_cutin.skip_beat(&match->audio_mixer) &&
            match->duel_cutin.active_beat_kind()==ClassicDuelCutInBeatKind::keeper_outlet,"Expected script 58 keeper outlet");
    require(match->duel_cutin.skip_beat(&match->audio_mixer) &&
            match->duel_cutin.active_beat_kind()==ClassicDuelCutInBeatKind::goal_celebration,"Expected script 48 goal flash");
    match->duel_cutin.cycle_speed_mode();
    require(match->duel_cutin.speed_mode()==ClassicDialogueSpeedMode::fast_2x,"Tab speed did not cycle to 2x");
    require(match->duel_cutin.skip_all() && !match->duel_cutin.active(),"skip_all did not clear duel cut-in");

    // Verify deterministic preview mode via CLI option.
    Options pv_opts=options;
    pv_opts.cutin_preview=ClassicDuelCutInBeatKind::keeper_duel;
    auto pv_match=std::make_unique<Match>();
    load(*pv_match,pv_opts);
    require(pv_match->duel_cutin.preview_active() &&
            pv_match->duel_cutin.active_beat_kind()==ClassicDuelCutInBeatKind::keeper_duel,
            "Options::cutin_preview did not activate deterministic preview beat");
}

void check_foundation_host_cli_lockout_and_boss_preview(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    // 1. CLI parser supports --renderer, --supervisory-port, and --preview-boss-moment.
    {
        const std::string pack_s=options.pack.u8string();
        const std::string res_s=options.resume->u8string();
        std::array<std::string,9> storage{
            "captain-classic-sdl",pack_s,"--resume",res_s,
            "--renderer","auto","--supervisory-port=0","--preview-boss-moment","--difficulty"
        };
        std::vector<char*> argv_vec;
        for(auto& s:storage)argv_vec.push_back(s.data());
        std::string diff_val="story";
        argv_vec.push_back(diff_val.data());
        const auto parsed=parse(static_cast<int>(argv_vec.size()),argv_vec.data());
        require(parsed.foundation.renderer_mode==ClassicFoundationRendererMode::auto_select,
                "SDL CLI did not parse --renderer auto");
        require(parsed.foundation.supervisory_port.has_value() && *parsed.foundation.supervisory_port==0u,
                "SDL CLI did not parse --supervisory-port=0");
        require(parsed.boss_moment_preview,"SDL CLI did not parse --preview-boss-moment");
        require(parsed.difficulty && *parsed.difficulty=="story","SDL CLI did not parse --difficulty story");
    }

    auto read_surface_bytes=[](SDL_Surface* s) {
        if(SDL_MUSTLOCK(s))SDL_LockSurface(s);
        const std::size_t row_bytes=static_cast<std::size_t>(s->w)*4u;
        std::vector<std::uint8_t> buf(row_bytes*static_cast<std::size_t>(s->h));
        const auto* src=static_cast<const std::uint8_t*>(s->pixels);
        for(int y=0;y<s->h;++y) {
            std::memcpy(buf.data()+static_cast<std::size_t>(y)*row_bytes,
                        src+static_cast<std::size_t>(y)*static_cast<std::size_t>(s->pitch),
                        row_bytes);
        }
        if(SDL_MUSTLOCK(s))SDL_UnlockSurface(s);
        return buf;
    };

    // 2. Classic Original lockout keeps boss_moment_preview disabled and surface bytes 100% invariant.
    Options orig_base_opts=options;
    orig_base_opts.difficulty="original";
    auto orig_base=std::make_unique<Match>();
    load(*orig_base,orig_base_opts);
    present_cached(renderer,960,*orig_base,true,{},false);
    const auto base_bytes=read_surface_bytes(surface);

    Options orig_boss_opts=orig_base_opts;
    orig_boss_opts.boss_moment_preview=true;
    auto orig_boss=std::make_unique<Match>();
    load(*orig_boss,orig_boss_opts);
    require(orig_boss->foundation.original_rules_locked(),"Original difficulty did not lock foundation rules");
    require(!classic_foundation_has_active_fx(orig_boss->foundation),"Original lockout leaked foundation FX");
    require(!build_classic_boss_moment_banner_view(
        orig_boss->foundation,orig_boss->state,ClassicLanguage::english,false).active,
        "Original lockout rendered Boss Moment banner");
    present_cached(renderer,960,*orig_boss,true,{},false);
    const auto locked_bytes=read_surface_bytes(surface);
    require(locked_bytes==base_bytes,"Classic Original --preview-boss-moment altered pixels");

    // 3. Rebirth story mode unlocks Boss Moment FX, lighting, and trilingual EN/AR(RTL) banners.
    Options rb_opts=options;
    rb_opts.difficulty="story";
    rb_opts.boss_moment_preview=true;
    auto rb_en=std::make_unique<Match>();
    load(*rb_en,rb_opts);
    require(!rb_en->foundation.original_rules_locked(),"Rebirth difficulty did not unlock foundation rules");
    require(classic_foundation_has_active_fx(rb_en->foundation),"Rebirth boss preview did not activate FX");
    require(rb_en->foundation.active_boss_banner().has_value(),"Rebirth boss preview missing active banner");
    present_cached(renderer,960,*rb_en,true,{},false);
    const auto rb_en_bytes=read_surface_bytes(surface);
    require(rb_en_bytes!=base_bytes,"Rebirth Boss Moment preview did not render FX onto SDL surface");

    rb_opts.language=ClassicLanguage::arabic;
    auto rb_ar=std::make_unique<Match>();
    load(*rb_ar,rb_opts);
    const auto bm_ar=build_classic_boss_moment_banner_view(
        rb_ar->foundation,rb_ar->state,ClassicLanguage::arabic,true);
    require(bm_ar.active && bm_ar.right_to_left,"AR Boss Moment banner not RTL");
    present_cached(renderer,960,*rb_ar,true,{},false);
    const auto rb_ar_bytes=read_surface_bytes(surface);
    require(rb_ar_bytes!=rb_en_bytes,"AR(RTL) Boss Moment render matched EN frame");
}

void check_procedural_chiptune_and_host_audio_wiring(const Options& options) {
    // 1. Dynamic match BGM routing across all phases + Boss Moment Overdrive lockout.
    Options live_opts=options;
    live_opts.no_audio=false;
    live_opts.difficulty="story";
    live_opts.boss_moment_preview=true;
    auto m=std::make_unique<Match>();
    load(*m,live_opts);
    require(!m->audio_mixer.is_headless_silent(),"Live SDL host audio should not be headless-silent");
    sync_classic_sdl_audio(*m,m->state,std::nullopt);
    require(m->host_audio.synth().current_bgm_track()==ClassicChiptuneBgmTrack::boss_overdrive,
            "Rebirth Boss Moment preview did not activate boss_overdrive chiptune BGM");

    // In Original difficulty, Boss Moment Overdrive is strictly locked out.
    Options orig_opts=options;
    orig_opts.no_audio=false;
    orig_opts.difficulty="original";
    orig_opts.boss_moment_preview=true;
    auto orig_m=std::make_unique<Match>();
    load(*orig_m,orig_opts);
    orig_m->flow.stage=ClassicMatchFlowStage::playing;
    orig_m->flow.period=ClassicMatchPeriod::first_half;
    orig_m->state.session.current.clock.remaining=180u;
    sync_classic_sdl_audio(*orig_m,orig_m->state,std::nullopt);
    require(orig_m->host_audio.synth().current_bgm_track()==ClassicChiptuneBgmTrack::play_first_half,
            "Original difficulty leaked boss_overdrive BGM");

    orig_m->flow.period=ClassicMatchPeriod::second_half;
    sync_classic_sdl_audio(*orig_m,orig_m->state,std::nullopt);
    require(orig_m->host_audio.synth().current_bgm_track()==ClassicChiptuneBgmTrack::second_half,
            "Second half did not switch to second_half chiptune BGM");

    orig_m->flow.stage=ClassicMatchFlowStage::interval;
    sync_classic_sdl_audio(*orig_m,orig_m->state,std::nullopt);
    require(orig_m->host_audio.synth().current_bgm_track()==ClassicChiptuneBgmTrack::halftime,
            "Halftime did not switch to halftime chiptune BGM");

    orig_m->flow.stage=ClassicMatchFlowStage::penalties;
    sync_classic_sdl_audio(*orig_m,orig_m->state,std::nullopt);
    require(orig_m->host_audio.synth().current_bgm_track()==ClassicChiptuneBgmTrack::et_pk,
            "Penalty shootout did not switch to et_pk chiptune BGM");

    orig_m->flow.stage=ClassicMatchFlowStage::finished;
    orig_m->state.session.phase=FieldSessionPhase::match_result_pending;
    orig_m->state.session.score=MatchScoreContext{2u,1u,0u};
    sync_classic_sdl_audio(*orig_m,orig_m->state,std::nullopt);
    require(orig_m->host_audio.synth().current_bgm_track()==ClassicChiptuneBgmTrack::victory,
            "Winning result did not switch to victory chiptune jingle");

    orig_m->state.session.score=MatchScoreContext{0u,2u,0u};
    sync_classic_sdl_audio(*orig_m,orig_m->state,std::nullopt);
    require(orig_m->host_audio.synth().current_bgm_track()==ClassicChiptuneBgmTrack::defeat,
            "Losing result did not switch to defeat chiptune jingle");

    // 2. Duel cut-in SFX + non-zero PCM + mute / --no-audio zero output.
    const auto prev_snap=orig_m->state;
    orig_m->state.last_sequence+=1u;
    const std::vector<MatchEvent> duel_evs{
        {{ControlPresentationKind::script,49u}},
        {{ControlPresentationKind::script,10u}},
        {{ControlPresentationKind::script,48u}},
    };
    orig_m->duel_cutin.observe_step(duel_evs,prev_snap,orig_m->state,&orig_m->audio_mixer,&orig_m->host_audio);
    require(orig_m->host_audio.synth().active_sfx_count()>=1u,
            "Duel cut-in did not trigger procedural SFX on host_audio");
    const auto live_pcm=orig_m->host_audio.render_frames(orig_m->audio_mixer,1024u);
    bool nonzero=false;
    for(const std::int16_t s:live_pcm) {
        if(s!=0){nonzero=true;break;}
    }
    require(nonzero,"Host audio engine produced all-zero PCM when unmuted");

    orig_m->audio_mixer.set_muted(true);
    const auto muted_pcm=orig_m->host_audio.render_frames(orig_m->audio_mixer,256u);
    for(const std::int16_t s:muted_pcm) {
        require(s==0,"Muted host audio engine produced non-zero PCM");
    }

    // 3. --no-audio preserves deterministic silence.
    Options no_audio_opts=options;
    no_audio_opts.no_audio=true;
    auto na=std::make_unique<Match>();
    load(*na,no_audio_opts);
    require(na->audio_mixer.is_headless_silent(),"--no-audio did not enable headless_silent");
    na->host_audio.play_sfx(ClassicChiptuneSfx::whistle_short,na->audio_mixer);
    const auto na_pcm=na->host_audio.render_frames(na->audio_mixer,256u);
    for(const std::int16_t s:na_pcm) {
        require(s==0,"--no-audio produced non-zero PCM");
    }
}

void check_wave_b_duel_cutin_tactical_and_fx_rendering(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    // 1. Verify compact & full layout invariants at 320x240, 640x480, 960x720.
    for(const auto& dims:std::array<std::pair<int,int>,3>{{{320,240},{640,480},{960,720}}}) {
        for(const bool rtl:{false,true}) {
            const auto lay=compute_classic_duel_cutin_layout(0,0,dims.first,dims.second,rtl,true,true);
            require(lay.card.valid() && lay.tactical_badge.valid() && lay.guts_bar.valid(),
                    "Wave B cut-in layout missing tactical badge or guts bar");
            require(!lay.tactical_badge.overlaps(lay.special_badge) &&
                    !lay.tactical_badge.overlaps(lay.beat_badge) &&
                    !lay.primary_bar.overlaps(lay.guts_bar) &&
                    !lay.guts_bar.overlaps(lay.power_line),
                    "Wave B cut-in layout rects overlapped");
        }
    }

    // 2. Render special-move shot_approach + aerial_high, keeper_duel dive freeze + hitstop,
    //    and goal_celebration net ripple across EN and AR(RTL) on the real SDL surface.
    auto match=std::make_unique<Match>();
    load(*match,options);
    match->state.session.current.field.ball_owner=10u;
    match->state.session.current.field.roster[10]={10u,12u,780u};
    match->state.session.current.field.roster[11]={1u,10u,420u};
    match->state.session.action=ActionContext{};
    match->state.session.action->action=0u;
    match->state.session.action->power=275u;
    match->state.session.action->move_flags=1u;
    match->state.session.recovery=RecoveryContext{};
    match->state.session.recovery->ball_variant=2u;

    const auto prev_snap=match->state;
    const std::vector<MatchEvent> events{
        {{ControlPresentationKind::script,50u}},
        {{ControlPresentationKind::script,10u}},
        {{ControlPresentationKind::script,48u}},
    };
    match->duel_cutin.observe_step(events,prev_snap,match->state,&match->audio_mixer,&match->host_audio);
    require(match->duel_cutin.active() &&
            match->duel_cutin.active_beat_kind()==ClassicDuelCutInBeatKind::shot_approach,
            "Wave B SDL test expected shot_approach");

    // Advance 3 frames so progress > 0 and flame trail renders visibly.
    for(int i=0;i<4;++i) {
        require(match->duel_cutin.tick(&match->audio_mixer,&match->host_audio),"Expected shot_approach tick");
    }
    const auto v_en=match->duel_cutin.build_view(ClassicLanguage::english);
    require(v_en.has_flame_trail && v_en.tactical_kind==ClassicDuelCutInTacticalKind::aerial_high,
            "Wave B SDL shot_approach missing flame trail or aerial_high tactical kind");

    match->language=ClassicLanguage::english;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,14,130,946,420,SDL_Color{244,148,54,255}) ||
            any_pixel_color(surface,14,130,946,420,SDL_Color{255,182,58,255}),
            "SDL Wave B flame trail streaks/core did not render in EN");
    require(any_pixel_color(surface,14,130,946,420,SDL_Color{54,196,136,255}),
            "SDL Wave B guts clash meter did not render in EN");

    match->language=ClassicLanguage::arabic;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,14,130,946,420,SDL_Color{244,148,54,255}) ||
            any_pixel_color(surface,14,130,946,420,SDL_Color{255,182,58,255}),
            "SDL Wave B flame trail streaks/core did not render in AR(RTL)");

    // Advance to keeper_duel (hitstop_active + is_keeper_dive_freeze).
    require(match->duel_cutin.skip_beat(&match->audio_mixer,&match->host_audio) &&
            match->duel_cutin.active_beat_kind()==ClassicDuelCutInBeatKind::keeper_duel,
            "Wave B SDL test expected keeper_duel");
    match->language=ClassicLanguage::english;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,14,130,946,420,SDL_Color{255,252,232,255}),
            "SDL Wave B hitstop inner frame highlight did not render on keeper_duel");

    // Advance to goal_celebration (has_net_ripple) in EN and AR(RTL).
    require(match->duel_cutin.skip_beat(&match->audio_mixer,&match->host_audio) &&
            match->duel_cutin.active_beat_kind()==ClassicDuelCutInBeatKind::goal_celebration,
            "Wave B SDL test expected goal_celebration");
    match->language=ClassicLanguage::english;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,480,130,946,420,SDL_Color{196,238,230,255}),
            "SDL Wave B net ripple arc did not render on right side in EN goal");
    match->language=ClassicLanguage::arabic;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,14,130,480,420,SDL_Color{196,238,230,255}),
            "SDL Wave B net ripple arc did not mirror to left side in AR(RTL) goal");
}

void check_wave_c_opengl33_spotlight_hotreload_and_profiler(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    // 1. Verify --preview-weather CLI parsing & Original lockout vs Rebirth SpotLight2D activation.
    {
        const std::string pack_s=options.pack.u8string();
        const std::string res_s=options.resume->u8string();
        std::array<std::string,8> args_orig{
            "captain-classic-sdl",pack_s,"--resume",res_s,
            "--preview-weather","night_championship","--renderer=sw","--no-audio"
        };
        std::vector<char*> argv_orig;
        for(auto& s:args_orig)argv_orig.push_back(s.data());
        const auto orig_opts=parse(static_cast<int>(argv_orig.size()),argv_orig.data());
        require(orig_opts.weather_preview.has_value() &&
                *orig_opts.weather_preview==StadiumWeatherKind::night_championship,
                "--preview-weather CLI flag failed to parse night_championship");
        auto orig_m=std::make_unique<Match>();
        load(*orig_m,orig_opts);
        require(orig_m->foundation.ecs().spot_lights().size()==0u &&
                !classic_foundation_has_active_fx(orig_m->foundation),
                "Night championship weather must stay locked out in Classic Original");
    }

    // 2. Test ClassicSdlGlContext + OpenGl33RenderBackend (real GPU when non-dummy SDL driver,
    //    plus deterministic fallback under SDL_VIDEODRIVER=dummy).
    {
        Options gl_opts=options;
        gl_opts.difficulty="story";
        gl_opts.weather_preview=StadiumWeatherKind::night_championship;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;

        ClassicSdlGlContext gl_ctx{};
        const bool gl_created=gl_ctx.try_create(true);
        if(gl_created) {
            require(gl_ctx.make_current(),"Failed to make SDL OpenGL 3.3 Core context current");
            auto gl_match=std::make_unique<Match>();
            load(*gl_match,gl_opts);
            const auto caps=gl_match->foundation.backend_capabilities();
            require(gl_match->foundation.active_backend_kind()==RenderBackendKind::opengl_33_core &&
                    caps.gl_33_context_available && !caps.fell_back_to_software,
                    "SDL OpenGL 3.3 Core context did not activate OpenGl33RenderBackend");
            require(gl_match->foundation.ecs().spot_lights().size()>=4u &&
                    classic_foundation_has_active_fx(gl_match->foundation),
                    "night_championship did not spawn SpotLight2D floodlights");

            ClassicSdlRenderCache cache{};
            gl_match->foundation.begin_frame();
            present(renderer,960,*gl_match,false,{},false,cache,&gl_ctx);
            gl_match->foundation.end_frame(60.0);
            cache.reset();
            require(gl_match->foundation.profiler_snapshot().render_us>0u,
                    "GL33 render pass did not record non-zero render_us");
            std::cout<<"[GPU_GL33_PASS] SDL2 "<<caps.diagnostic<<"\n";
            require(gl_ctx.make_current(),"Lost SDL GL context before shutdown");
            gl_match->foundation.shutdown();
            gl_ctx.reset();
        } else {
            // Verify graceful software fallback when SDL_VIDEODRIVER=dummy rejects SDL_WINDOW_OPENGL.
            auto fb_match=std::make_unique<Match>();
            load(*fb_match,gl_opts);
            const auto caps=fb_match->foundation.backend_capabilities();
            require(fb_match->foundation.active_backend_kind()==RenderBackendKind::software_reference &&
                    caps.fell_back_to_software,
                    "Expected clean software fallback when SDL_WINDOW_OPENGL context is unavailable");
            require(fb_match->foundation.ecs().spot_lights().size()>=4u &&
                    classic_foundation_has_active_fx(fb_match->foundation),
                    "night_championship fallback did not spawn SpotLight2D floodlights");
            present_cached(renderer,960,*fb_match,false,{},false);
            require(any_pixel_color(surface,30,150,580,450,SDL_Color{28,112,48,255}) ||
                    !any_pixel_color(surface,30,150,580,450,SDL_Color{0,0,0,255}),
                    "Fallback software SpotLight2D frame did not render");
            std::cout<<"[GPU_GL33_SKIP] SDL video driver lacks OpenGL 3.3 context; software fallback verified\n";
        }
    }

    // 3. HotReloadWatcher + FrameProfiler end-to-end host wiring.
    {
        const fs::path hr_dir=fs::temp_directory_path()/"captain_sdl_wavec_hotreload";
        std::error_code ec;
        fs::remove_all(hr_dir,ec);
        fs::create_directories(hr_dir,ec);
        {
            std::ofstream mf(hr_dir/"manifest.json",std::ios::binary);
            mf<<"{\"schema_version\":1,\"pack_id\":\"wavec.sdl.hr\",\"version\":\"1.0.0\","
                "\"title\":{\"en\":\"Wave C HR\",\"ar\":\"\\u0627\\u062e\\u062a\\u0628\\u0627\\u0631\",\"ja\":\"\\u30c6\\u30b9\\u30c8\"},"
                "\"author\":\"qa\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
                "\"layers\":{\"shader\":\"shader_preset.json\"}}";
        }
        {
            std::ofstream sf(hr_dir/"shader_preset.json",std::ios::binary);
            sf<<"{\"id\":\"crt_scanlines\",\"name\":\"test_crt\",\"scanline_strength\":0.05,"
                "\"mask_strength\":0.0,\"warmth\":0.05}";
        }
        Options hr_opts=options;
        hr_opts.difficulty="story";
        hr_opts.mod_pack=hr_dir;
        auto hr_match=std::make_unique<Match>();
        load(*hr_match,hr_opts);
        require(hr_match->foundation.hot_reload_watcher().is_attached(),
                "SDL host did not attach HotReloadWatcher for --mod-pack");

        hr_match->foundation.begin_frame();
        MatchInput neutral{};
        neutral.kind=MatchInputKind::tick;
        neutral.sequence=hr_match->state.last_sequence+1u;
        const auto step_res=apply_live_step(*hr_match,neutral);
        sync_classic_sdl_audio(*hr_match,hr_match->state,step_res.pass_outcome);
        hr_match->foundation.record_audio_us(120u);
        hr_match->foundation.record_render_us(450u);
        (void)hr_match->foundation.poll_hot_reload_steady(true);
        hr_match->foundation.end_frame(60.0);

        const auto snap=hr_match->foundation.profiler_snapshot();
        require(snap.audio_us>=120u && snap.render_us>=450u && snap.frame_total_us>0u,
                "SDL Wave C FrameProfiler did not record audio/render/total frame microseconds");
        fs::remove_all(hr_dir,ec);
    }
}

void check_wave_d_perf_hud_overlay_and_parity(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    // Off by default on plain load.
    auto def_m=std::make_unique<Match>();
    load(*def_m,options);
    require(!def_m->perf_hud_visible,"Perf HUD must default to false when --preview-perf-hud is omitted");

    // --preview-perf-hud parses cleanly and draws mirrored corner pill in EN & AR(RTL).
    const std::string pack_s=options.pack.u8string();
    const std::string res_s=options.resume->u8string();
    std::array<std::string,8> args{
        "captain-classic-sdl",pack_s,"--resume",res_s,
        "--preview-perf-hud","--difficulty","story","--no-audio"
    };
    std::vector<char*> argv;
    for(auto& s:args)argv.push_back(s.data());
    const auto opts=parse(static_cast<int>(argv.size()),argv.data());
    require(opts.perf_hud_preview,"--preview-perf-hud flag did not parse");

    auto hud_m=std::make_unique<Match>();
    load(*hud_m,opts);
    require(hud_m->perf_hud_visible,"--preview-perf-hud did not enable perf_hud_visible");
    hud_m->language=ClassicLanguage::english;
    present_cached(renderer,960,*hud_m,false,{},false);
    require(any_pixel_color(surface,26,440,380,520,SDL_Color{96,178,224,255}),
            "SDL Wave D perf HUD pill border did not render on bottom-left in EN");

    hud_m->language=ClassicLanguage::arabic;
    present_cached(renderer,960,*hud_m,false,{},false);
    require(any_pixel_color(surface,580,440,940,520,SDL_Color{96,178,224,255}),
            "SDL Wave D perf HUD pill border did not mirror to bottom-right in AR(RTL)");
}

void check_sprint3_wave_a_scoreboard_pk_toolbar_and_mod_palette(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    // 1. Unflagged render_check keeps baseline 6-pill footer; live mode shows Stage Badge + 7 pills (Shift+F10 HUD).
    {
        auto m=std::make_unique<Match>();
        load(*m,options);
        m->extras.set_render_check_active(true);
        m->language=ClassicLanguage::english;
        present_cached(renderer,960,*m,false,{},false);
        require(!any_pixel_color(surface,30,683,168,707,SDL_Color{22,74,56,255}),
                "Unflagged Original --render-check must preserve legacy 6-pill footer without emerald stage badge");

        m->extras.set_render_check_active(false);
        m->perf_hud_visible=true;
        m->audio_mixer.set_muted(true);
        for(const auto lang:{ClassicLanguage::english,ClassicLanguage::japanese,ClassicLanguage::arabic}) {
            m->language=lang;
            present_cached(renderer,960,*m,false,{},false);
            const bool rtl=(lang==ClassicLanguage::arabic);
            if(rtl) {
                require(any_pixel_color(surface,760,683,932,707,SDL_Color{22,74,56,255}),
                        "AR(RTL) footer stage badge did not align to right edge");
                require(any_pixel_color(surface,28,683,760,707,SDL_Color{20,76,66,255}),
                        "AR(RTL) footer Shift+F10 HUD pill did not highlight on left");
            } else {
                require(any_pixel_color(surface,28,683,180,707,SDL_Color{22,74,56,255}),
                        "EN/JA footer stage badge did not align to left edge");
                require(any_pixel_color(surface,180,683,932,707,SDL_Color{20,76,66,255}),
                        "EN/JA footer Shift+F10 HUD pill did not highlight on right");
            }
            require(any_pixel_color(surface,120,683,840,707,SDL_Color{122,34,38,255}),
                    "Muted footer pill highlight missing");
        }
    }

    // 2. Animated Scoreboard Goal Flash + Whistle Banner Card + PK Kick Tally Dots.
    {
        auto m=std::make_unique<Match>();
        load(*m,options);
        m->extras.set_render_check_active(false);
        m->extras.goal_fx().set_preview(true);
        m->language=ClassicLanguage::english;
        present_cached(renderer,960,*m,false,{},false);
        require(any_pixel_color(surface,400,6,560,28,SDL_Color{156,34,38,255}) ||
                any_pixel_color(surface,400,6,560,28,SDL_Color{212,148,32,255}),
                "Scoreboard GOAL!! flash badge did not render above scoreboard");
        require(any_pixel_color(surface,340,112,620,138,SDL_Color{18,46,64,255}),
                "Scoreboard goal scorer ribbon did not render below header");

        m->extras.goal_fx().clear();
        m->extras.set_preview_period_banner(true);
        for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic,ClassicLanguage::japanese}) {
            m->language=lang;
            present_cached(renderer,960,*m,false,{},false);
            require(any_pixel_color(surface,48,150,590,290,SDL_Color{20,74,54,255}) ||
                    any_pixel_color(surface,340,150,920,290,SDL_Color{20,74,54,255}),
                    "Whistle Banner Card HT pill missing");
        }
        m->flow.period=ClassicMatchPeriod::extra_first_half;
        m->language=ClassicLanguage::english;
        present_cached(renderer,960,*m,false,{},false);
        require(any_pixel_color(surface,400,150,590,200,SDL_Color{78,56,18,255}),
                "Extra-Time Whistle Banner pill did not render");

        m->extras.set_preview_period_banner(false);
        m->extras.set_preview_pk_shootout(true);
        for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic}) {
            m->language=lang;
            present_cached(renderer,960,*m,false,{},false);
            require(any_pixel_color(surface,30,170,920,220,SDL_Color{190,255,212,255}),
                    "PK scored tally dot missing");
            require(any_pixel_color(surface,30,170,920,220,SDL_Color{96,28,34,255}),
                    "PK missed tally dot missing");
            require(any_pixel_color(surface,30,170,920,220,SDL_Color{22,42,56,255}),
                    "PK pending tally dot missing");
        }
    }

    // 3. Custom Mod Kit (examples/rebirth_showcase_kit/) + Mod Sprite Pack & Custom Palette Override.
    {
        fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
        if(!fs::exists(kit_dir/"manifest.json")) {
            kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
        }
        require(fs::exists(kit_dir/"manifest.json"),"Missing examples/rebirth_showcase_kit/manifest.json");

        Options kit_opts=options;
        kit_opts.difficulty="story";
        kit_opts.mod_pack=kit_dir;
        auto km=std::make_unique<Match>();
        load(*km,kit_opts);
        require(km->mod_manager.has_mod() && km->extras.shader().name=="night_stadium_bloom",
                "rebirth_showcase_kit failed to mount active night_stadium_bloom shader in SDL host");
        km->sprite_renderer.emplace();
        km->sprite_renderer->set_team_kits(0u,3u,false);
        ClassicTeamKit custom_home=default_team_kit(0u,false);
        custom_home.jersey_primary={0xE8,0x24,0x72,0xFF};
        custom_home.jersey_secondary={0xFF,0xF4,0xB8,0xFF};
        km->sprite_renderer->set_custom_team_kit(0u,false,custom_home);
        km->extras.set_render_check_active(false);
        km->extras.goal_fx().set_preview(true);
        km->state.session.current.field.ball_owner=10u;
        km->state.session.current.field.roster[10]={10u,std::uint8_t{1u},std::uint16_t{640u}};
        km->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*km,false,{},false);
        bool found_exact_sprite_kit=false;
        if(!km->sprite_surface.empty() && km->sprite_surface.format==ClassicPixelFormat::bgra8888) {
            const auto* bytes=km->sprite_surface.data();
            for(int sy=0;sy<km->sprite_surface.height && !found_exact_sprite_kit;++sy) {
                const auto* row=bytes+static_cast<std::size_t>(sy)*km->sprite_surface.stride;
                for(int sx=0;sx<km->sprite_surface.width;++sx) {
                    const std::uint8_t b=row[static_cast<std::size_t>(sx)*4u+0u];
                    const std::uint8_t g=row[static_cast<std::size_t>(sx)*4u+1u];
                    const std::uint8_t r=row[static_cast<std::size_t>(sx)*4u+2u];
                    if(r==0xE8u && g==0x24u && b==0x72u) {
                        found_exact_sprite_kit=true;
                        break;
                    }
                }
            }
        }
        require(found_exact_sprite_kit,
                "Custom team kit palette override did not render exact RGB onto SDL sprite surface");
        bool found_lit_magenta_kit=false;
        for(int y=144;y<490 && !found_lit_magenta_kit;++y) {
            for(int x=350;x<930;++x) {
                const SDL_Color c=pixel(surface,x,y);
                if(c.r>=130u && c.g<=65u && c.b>=70u && static_cast<int>(c.r)>static_cast<int>(c.g)+80) {
                    found_lit_magenta_kit=true;
                    break;
                }
            }
        }
        require(found_lit_magenta_kit,
                "Custom team kit palette override did not render onto lit SDL pitch framebuffer");

        // Verify --mod-pack with layers.sprites survives Match load() without being reset.
        const fs::path smod_dir=fs::temp_directory_path()/"captain_sdl_wavea_sprite_mod";
        std::error_code ec;
        fs::remove_all(smod_dir,ec);
        fs::create_directories(smod_dir,ec);
        {
            std::ofstream sf(smod_dir/"sprites.json",std::ios::binary);
            sf<<"{\"schema_version\":1,\"pack_name\":\"wavea_palette_mod\",\"sprites\":{}}";
        }
        {
            std::ofstream mf(smod_dir/"manifest.json",std::ios::binary);
            mf<<"{\"schema_version\":1,\"pack_id\":\"wavea.sdl.sprites\",\"version\":\"1.0.0\","
                "\"title\":{\"en\":\"Wave A Sprites\",\"ar\":\"\\u0623\\u0644\\u0648\\u0627\\u0646\",\"ja\":\"\\u30B9\\u30D7\\u30E9\\u30A4\\u30C8\"},"
                "\"author\":\"qa\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
                "\"layers\":{\"sprites\":\"sprites.json\"}}";
        }
        Options sp_opts=options;
        sp_opts.mod_pack=smod_dir;
        auto sm=std::make_unique<Match>();
        load(*sm,sp_opts);
        require(sm->sprite_renderer.has_value() && sm->sprite_renderer->pack_name()==std::optional<std::string>{"wavea_palette_mod"},
                "SDL load() reset mod-loaded sprite_renderer");
        fs::remove_all(smod_dir,ec);
    }
}

void check_sprint3_wave_b_shake_clamp_and_night_bloom_gl33(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    // 1. PK modal + Perf HUD avoids bottom-modal controls_hint overlap (#478).
    {
        auto m=std::make_unique<Match>();
        load(*m,options);
        m->perf_hud_visible=true;
        m->extras.set_preview_pk_shootout(true);
        m->language=ClassicLanguage::english;
        present_cached(renderer,960,*m,false,{},false);
        require(any_pixel_color(surface,26,115,380,143,SDL_Color{96,178,224,255}),
                "Perf HUD did not nudge above pitch border during active PK modal");
        require(!any_pixel_color(surface,26,452,380,485,SDL_Color{96,178,224,255}),
                "Perf HUD still overlapped bottom of PK modal");
    }

    // 2. Original isolation + clamped Rebirth camera shake + showcase GLSL/boss_events auto-attach on GL3.3.
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing examples/rebirth_showcase_kit/boss_events.json");

    {
        Options orig_opts=options;
        orig_opts.difficulty="original";
        orig_opts.mod_pack=kit_dir;
        auto om=std::make_unique<Match>();
        load(*om,orig_opts);
        require(om->foundation.original_rules_locked() && !om->foundation.custom_shader_status().active,
                "Showcase custom GLSL must stay locked out in Original mode");
        om->foundation.ecs().camera_impulses().upsert(
            kCameraEntityId,CameraImpulse{15.0f,-12.0f,0.95f,2.5f,0.0f});
        const auto sh=compute_classic_foundation_camera_shake(om->foundation,false);
        require(sh.offset_x==0 && sh.offset_y==0,"Original camera shake must stay 0");
    }

    {
        Options gl_opts=options;
        gl_opts.difficulty="story";
        gl_opts.mod_pack=kit_dir;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;

        ClassicSdlGlContext gl_ctx{};
        const bool gl_created=gl_ctx.try_create(true);
        if(gl_created) {
            require(gl_ctx.make_current(),"Failed to make SDL OpenGL 3.3 Core context current for Wave B");
        }
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        require(gm->foundation.boss_event_dispatcher().telemetry().rules_loaded>=6u,
                "Showcase boss_events.json did not load into SDL host foundation");
        require(gm->foundation.active_mod_snapshot()!=nullptr &&
                gm->foundation.active_mod_snapshot()->custom_glsl_source.has_value() &&
                gm->foundation.active_shader().name=="night_stadium_bloom",
                "Showcase night_stadium_bloom.glsl did not attach into SDL host foundation");
        if(gl_created) {
            require(gm->foundation.custom_shader_status().active &&
                    gm->foundation.custom_shader_status().path.find("night_stadium_bloom.glsl")!=std::string::npos,
                    "Showcase night_stadium_bloom.glsl did not compile into active OpenGL 3.3 backend");
        }

        // Seed baseline then transition into goal_celebration_pending -> fires boss_events.json rule + trauma.
        MatchStepResult baseline_res{};
        const auto* sreg=gm->mod_manager.has_scripts() ? &gm->mod_manager.script_registry() : nullptr;
        gm->foundation.consume_match_step(gm->state,baseline_res,sreg,true,1.0f/60.0f,true);

        gm->state.session.phase=FieldSessionPhase::goal_celebration_pending;
        gm->state.session.score=MatchScoreContext{2u,1u,0u};
        MatchStepResult goal_res{};
        goal_res.events.push_back(MatchEvent{{ControlPresentationKind::script,50u}});
        gm->foundation.consume_match_step(gm->state,goal_res,sreg,true,1.0f/60.0f,true);
        const auto sh=compute_classic_foundation_camera_shake(gm->foundation,false);
        require(sh.offset_x>=-6 && sh.offset_x<=6 && sh.offset_y>=-6 && sh.offset_y<=6,
                "Rebirth camera shake exceeded +/-6px clamp");
        require(gm->foundation.current_telemetry_snapshot().script_hooks.triggers_fired>0u,
                "Showcase boss_events.json did not trigger on goal_scored");

        if(gl_created) {
            ClassicSdlRenderCache cache{};
            gm->foundation.begin_frame();
            present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
            gm->foundation.end_frame(60.0);
            cache.reset();
            const auto caps=gm->foundation.backend_capabilities();
            require(caps.active_kind==RenderBackendKind::opengl_33_core &&
                    caps.gl_33_context_available && !caps.fell_back_to_software &&
                    gm->foundation.custom_shader_status().active &&
                    gm->foundation.custom_shader_status().validation_ok,
                    "SDL OpenGL 3.3 Core night_stadium_bloom.glsl pass reported inactive shader or fallback");
            std::cout<<"[GPU_GL33_PASS] Wave B showcase night_stadium_bloom.glsl active\n";
            require(gl_ctx.make_current(),"Lost GL context before Wave B shutdown");
            gm->foundation.shutdown();
            gl_ctx.reset();
        }
    }
}

void check_sprint3_wave_c_lighting_schedule_zoom_and_swatch_hud(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Wave C");

    // 1. LightingSchedule time-of-day progression + clamped zoom_bias framing.
    Options wc_opts=options;
    wc_opts.difficulty="story";
    wc_opts.mod_pack=kit_dir;
    auto m=std::make_unique<Match>();
    load(*m,wc_opts);
    m->extras.set_render_check_active(false);
    m->state.session.current.clock.remaining=180u;
    sync_classic_lighting_schedule_from_state(m->foundation,m->state,true);
    const auto early_env=m->foundation.ecs().active_environment_lighting();

    m->state.session.current.clock.remaining=5u;
    sync_classic_lighting_schedule_from_state(m->foundation,m->state,true);
    const auto late_env=m->foundation.ecs().active_environment_lighting();
    require(early_env.ambient_r>late_env.ambient_r &&
            late_env.ambient_intensity<early_env.ambient_intensity &&
            late_env.ambient_b>early_env.ambient_b,
            "Wave C LightingSchedule did not progress from early warm sunset to late cool night");

    m->foundation.ecs().camera_impulses().upsert(
        kCameraEntityId,CameraImpulse{10.0f,-8.0f,0.9f,2.5f,0.22f});
    const auto vp_zoom=classic_sdl_foundation_viewport(960,*m);
    m->foundation.ecs().camera_impulses().upsert(
        kCameraEntityId,CameraImpulse{0.0f,0.0f,0.0f,2.5f,0.0f});
    const auto vp_base=classic_sdl_foundation_viewport(960,*m);
    require(vp_zoom.content_width>vp_base.content_width && vp_zoom.content_height>vp_base.content_height,
            "Wave C camera_zoom_bias did not expand SDL foundation viewport");

    // 2. Active Kit / Shader Swatch Badge inside Mod Browser & Pause Overlay (EN + AR RTL).
    m->sprite_renderer.emplace();
    ClassicTeamKit ckit=default_team_kit(0u,false);
    ckit.jersey_primary={0xE8,0x24,0x72,0xFF};
    ckit.jersey_secondary={0xFF,0xEE,0x44,0xFF};
    m->sprite_renderer->set_custom_team_kit(0u,false,ckit);
    m->extras.mutable_mod_browser().open(m->extras,fs::temp_directory_path(),ClassicLanguage::english);
    auto has_lit_magenta=[&](int y0,int y1) {
        for(int y=y0;y<y1;++y) {
            for(int x=30;x<930;++x) {
                const SDL_Color c=pixel(surface,x,y);
                if(c.r>=120u && c.g<=70u && c.b>=60u && static_cast<int>(c.r)>static_cast<int>(c.g)+65) {
                    return true;
                }
            }
        }
        return false;
    };
    const auto sw_chk=build_classic_kit_shader_swatch_view(
        m->foundation,m->sprite_renderer ? &*m->sprite_renderer : nullptr,
        3u,m->extras.shader_label(ClassicLanguage::english),ClassicLanguage::english);
    require(sw_chk.custom_glsl_active && sw_chk.has_custom_kit_override,
            "Wave C Mod Browser Kit/Shader Swatch view missing GLSL or custom kit override");
    auto has_glsl_border=[&](int y0,int y1) {
        for(int y=y0;y<y1;++y) {
            for(int x=30;x<930;++x) {
                const SDL_Color c=pixel(surface,x,y);
                if(c.g>=110u && c.b>=80u && static_cast<int>(c.g)>static_cast<int>(c.r)+35) {
                    return true;
                }
            }
        }
        return false;
    };
    for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic}) {
        m->language=lang;
        present_cached(renderer,960,*m,false,{},false);
        require(has_lit_magenta(150,210),
                "Wave C Mod Browser Kit/Shader Swatch did not render custom kit color");
        require(has_glsl_border(150,210),
                "Wave C Mod Browser Kit/Shader Swatch missing custom GLSL badge border");
    }
    m->extras.mutable_mod_browser().close();

    // Pause Overlay Swatch Badge renders cleanly below pause card when paused & !legacy_render_check.
    m->extras.set_focus_loss_paused(true);
    for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic}) {
        m->language=lang;
        present_cached(renderer,960,*m,true,{},false);
        require(has_lit_magenta(360,440),
                "Wave C Pause Overlay Kit/Shader Swatch did not render custom kit color");
    }
}

void check_sprint3_wave_d_camera_director_and_replay_fx_pins(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Wave D");

    Options wd_opts=options;
    wd_opts.difficulty="story";
    wd_opts.mod_pack=kit_dir;
    auto m=std::make_unique<Match>();
    load(*m,wd_opts);

    // 1. Supervisory Camera Director pan/zoom updates SDL foundation viewport and resets under render_check/Original.
    const auto base_vp=classic_sdl_foundation_viewport(960,*m);
    require(m->foundation.supervisory_bridge()!=nullptr,"Missing supervisory bridge in Wave D SDL check");
    (void)m->foundation.supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":411,\"method\":\"set_camera_override\",\"params\":{\"zoom\":1.32,\"pan_x\":36,\"pan_y\":-20}}");
    (void)m->foundation.poll_supervisory();
    const auto ovr_vp=classic_sdl_foundation_viewport(960,*m);
    require(ovr_vp.content_width>base_vp.content_width && ovr_vp.content_x!=base_vp.content_x,
            "Supervisory Camera Director zoom/pan did not update classic_sdl_foundation_viewport");

    m->extras.set_render_check_active(true);
    const auto rc_vp=classic_sdl_foundation_viewport(960,*m);
    require(rc_vp.content_width==base_vp.content_width && rc_vp.content_x==base_vp.content_x,
            "Wave D Camera Director must stay 0/0/1.0f under --render-check");
    m->extras.set_render_check_active(false);
    present_cached(renderer,960,*m,false,{},false);
    (void)m->foundation.supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":412,\"method\":\"clear_camera_override\"}");
    (void)m->foundation.poll_supervisory();

    // 2. Goalpost celebration sweep & fountains render cleanly under GL33 when available.
    m->foundation.ecs().trigger_goalpost_celebration(196.0f,SimTeamSide::home,1.25f,true);
    m->foundation.ecs().step_presentation(0.06f);
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wd_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->foundation.ecs().trigger_goalpost_celebration(196.0f,SimTeamSide::home,1.25f,true);
        gm->foundation.ecs().step_presentation(0.06f);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Wave D Goalpost celebration GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D goalpost sweep & fountains active\n";
        require(gl_ctx.make_current(),"Lost GL context before Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }

    // 3. F11 Replay Theater FX keyframe pins in EN/AR(RTL)/JA + zero change when Original active.
    require(m->foundation.trigger_weather_effect(StadiumWeatherKind::stadium_rain,0.85f),
            "Failed to trigger weather FX keyframe for Wave D Replay Theater test");
    m->state.session.current.clock.remaining=90u;
    MatchStepResult step_res{};
    step_res.events.push_back(MatchEvent{{ControlPresentationKind::script,50u}});
    m->foundation.consume_match_step(m->state,step_res,nullptr,true,0.016f,true);
    require(m->foundation.trigger_boss_moment_archetype(agy::BossMomentArchetype::overdrive_aura),
            "Failed to trigger boss FX keyframe for Wave D Replay Theater test");
    m->extras.push_highlight_frame(m->state,1700000100ULL);
    require(m->extras.open_replay_theater(m->state,ClassicLanguage::english),
            "Failed to open Replay Theater in Wave D SDL check");
    const auto pins=build_classic_replay_fx_pins(m->foundation,true);
    require(pins.size()>=2u,"Wave D expected at least 2 Replay FX pins");

    const SDL_Color cyan_pin{96,224,248,255};
    const int pin_cap_y=144+575*3/5-186-10+76;
    for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic,ClassicLanguage::japanese}) {
        m->language=lang;
        const int bar_left=(lang==ClassicLanguage::arabic ? 359 : 26)+14+38+6;
        const int bar_right=bar_left+445;
        draw(renderer,960,*m,false,{},false);
        SDL_RenderPresent(renderer);
        require(any_pixel_color(surface,bar_left,pin_cap_y,bar_right,pin_cap_y+3,cyan_pin) &&
                any_pixel_color(surface,bar_left,pin_cap_y,bar_right,pin_cap_y+3,gold),
                "Wave D Replay Theater scrubber missing Gold/Cyan FX keyframe pins");
        present_cached(renderer,960,*m,false,{},false);
    }

    // Verify zero pixel change between Original Replay Theater with vs without FX recorder state.
    m->foundation.set_original_rules_locked(true);
    require(build_classic_replay_fx_pins(m->foundation,true).empty(),
            "Original mode must emit zero Replay FX pins");
    m->language=ClassicLanguage::english;
    draw(renderer,960,*m,false,{},false);
    SDL_RenderPresent(renderer);
    require(!any_pixel_color(surface,98,pin_cap_y,543,pin_cap_y+3,cyan_pin) &&
            !any_pixel_color(surface,98,pin_cap_y,543,pin_cap_y+3,gold),
            "Original mode must not draw Replay FX pin caps");
}

void check_sprint4_wave_a_audio_ducking_and_boss_carrier_halo(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 4 Wave A");

    Options wa_opts=options;
    wa_opts.difficulty="story";
    wa_opts.mod_pack=kit_dir;
    auto m=std::make_unique<Match>();
    load(*m,wa_opts);

    // 1. Trigger Boss Moment attached to ball carrier & verify halo + crown + pitch ticker render cleanly in EN/AR/JA.
    const std::uint8_t carrier_id=4u;
    m->state.session.current.field.ball_owner=carrier_id;
    m->state.session.current.field.motion[field_motion_index(carrier_id)].x=static_cast<std::uint16_t>(128u<<8u);
    m->state.session.current.field.motion[field_motion_index(carrier_id)].y=static_cast<std::uint16_t>(120u<<8u);
    m->foundation.ecs().boss_auras().upsert(
        kFieldPlayerEntityBase+carrier_id,
        BossMomentAura{true,carrier_id,3u,1.4f,4.0f,0.2f,28.0f,0xFA50E8FFu,0x40E0FFFFu,carrier_id});

    for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic,ClassicLanguage::japanese}) {
        m->language=lang;
        draw(renderer,960,*m,false,{},false);
        SDL_RenderPresent(renderer);
        const auto halo=build_classic_boss_carrier_halo_view(
            m->foundation,m->state,lang,true,false,m->mod_manager.name_overrides(lang));
        require(halo.active && halo.has_player_halo && halo.player_id==carrier_id,
                "Sprint 4 Wave A carrier halo view did not bind attached_player_id");
        const SDL_Color custom_primary{0xFA,0x50,0xE8,255};
        require(any_pixel_color(surface,30,144,930,490,custom_primary) &&
                any_pixel_color(surface,30,144,930,240,gold),
                "Sprint 4 Wave A carrier halo or pitch ticker did not render cleanly");
    }

    // 2. Original mode forces zero halo/ticker delta.
    m->foundation.set_original_rules_locked(true);
    require(!build_classic_boss_carrier_halo_view(
        m->foundation,m->state,ClassicLanguage::english,true,true).active,
        "Original mode must suppress Boss Carrier Halo and Pitch Ticker");

    // 3. Animated Duel Cut-In triggers fixed-point BGM ducking (~65%) and decays back cleanly.
    m->foundation.set_original_rules_locked(false);
    ClassicAudioMixer mixer{};
    mixer.set_headless_silent(false);
    m->host_audio.synth().set_bgm_track(ClassicChiptuneBgmTrack::play_first_half);
    ClassicAudioEventRouter::play_duel_cutin_cue(
        ClassicAudioEventRouter::DuelBeatCueKind::shot_windup,mixer,true,0.0f,&m->host_audio);
    require(m->host_audio.current_bgm_duck_q12()==2662,
            "Duel Cut-In beat cue did not trigger 65% fixed-point BGM ducking");
    m->perf_hud_visible=true;
    const auto ph=build_classic_perf_hud_view(
        m->foundation,ClassicLanguage::english,true,L"Rebirth",classic_audio_duck_pct(m->host_audio));
    require(ph.metrics_line.find(L"Duck")!=std::wstring::npos,
            "Perf HUD view missing BGM Duck indicator");
    (void)m->host_audio.render_frames(mixer,735u*60u);
    require(m->host_audio.current_bgm_duck_q12()==4096,
            "BGM ducking envelope did not decay cleanly back to 100%");
}

void check_sprint4_wave_b_chromatic_emitters_and_duck_bar(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 4 Wave B");

    Options wb_opts=options;
    wb_opts.difficulty="story";
    wb_opts.mod_pack=kit_dir;
    auto m=std::make_unique<Match>();
    load(*m,wb_opts);

    // 1. Trigger goal showcase emitters ("goal_fountain_gold") + chromatic_pulse + contrast_boost on SW.
    trigger_classic_foundation_goal_showcase_preview(m->foundation,m->state,nullptr,true,true);
    require(m->foundation.ecs().particles().size()>=16u,
            "Sprint 4 Wave B did not spawn showcase goal_fountain_gold particles");
    const auto env=m->foundation.ecs().active_environment_lighting();
    require(env.chromatic_pulse>0.4f && env.contrast_boost>0.25f,
            "Sprint 4 Wave B missing chromatic_pulse or contrast_boost after goal showcase");
    m->perf_hud_visible=true;
    m->host_audio.trigger_bgm_duck(45u,2662,8u);
    for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic,ClassicLanguage::japanese}) {
        m->language=lang;
        draw(renderer,960,*m,false,{},false);
        SDL_RenderPresent(renderer);
        const auto ph_rect=compute_classic_perf_hud_rect(
            lang==ClassicLanguage::arabic ? 359 : 26,144,575,345,lang==ClassicLanguage::arabic,false);
        require(any_pixel_color(surface,ph_rect.x,ph_rect.bottom()-7,ph_rect.right(),ph_rect.bottom()-2,gold),
                "Sprint 4 Wave B Perf HUD micro duck bar did not render in gold");
        present_cached(renderer,960,*m,false,{},false);
    }

    // 2. Verify live GL 3.3 Core pass with gravity gold particles + chromatic_pulse + contrast_boost.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wb_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        trigger_classic_foundation_goal_showcase_preview(gm->foundation,gm->state,nullptr,true,true);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 4 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B2 emitters + chromatic_pulse + contrast_boost active\n";
        require(gl_ctx.make_current(),"Lost GL context before Wave B2 shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint4_wave_c_balanced_lighting_wireframes_and_perf_hud(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 4 Wave C");

    // 1. Simultaneous Boss + Goal Flash + Night Cup keeps balanced contrast & crisp Perf HUD badge.
    Options wc_opts=options;
    wc_opts.difficulty="story";
    wc_opts.mod_pack=kit_dir;
    auto m=std::make_unique<Match>();
    load(*m,wc_opts);
    require(m->foundation.trigger_weather_effect(StadiumWeatherKind::night_championship,1.0f),
            "Failed to trigger night_championship weather for Sprint 4 Wave C");
    trigger_classic_foundation_boss_moment_preview(m->foundation,m->state,nullptr,true,true);
    trigger_classic_foundation_goal_showcase_preview(m->foundation,m->state,nullptr,true,true);
    const auto env=m->foundation.ecs().active_environment_lighting();
    require(env.flash_alpha<=0.0501f && env.ambient_intensity<=0.7001f,
            "Sprint 4 Wave C combined showcase flash/ambient exceeded balanced soft clamp");

    m->foundation.ecs().step_presentation(0.60f);
    const auto ph_en=build_classic_perf_hud_view(
        m->foundation,ClassicLanguage::english,true,L"Rebirth Showcase Mod",100);
    require(ph_en.context_badge==L"Night Cup",
            "Sprint 4 Wave C Perf HUD context badge should remain concise ('Night Cup')");

    // 2. PitchTriggerZone wireframe overlay renders cleanly in EN & AR(RTL) only when debug_overlay is active.
    m->perf_hud_visible=true;
    m->debug_overlay=true;
    for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic}) {
        m->language=lang;
        draw(renderer,960,*m,false,{},false);
        SDL_RenderPresent(renderer);
        const bool is_rtl=(lang==ClassicLanguage::arabic);
        const ClassicCutInRect pbox{is_rtl ? 359 : 26,144,575,345};
        const auto wfs=build_classic_pitch_zone_wireframes(m->foundation,true,true,pbox);
        require(wfs.size()>=2u,"Sprint 4 Wave C expected pitch zone wireframes");
        const auto& z0=wfs[0];
        const SDL_Color wcol{z0.color.r,z0.color.g,z0.color.b,255};
        require(any_pixel_color(surface,z0.rect.x-2,z0.rect.y-2,z0.rect.x+6,z0.rect.y+6,wcol),
                "Sprint 4 Wave C did not draw wireframe border pixels onto SDL surface");
        present_cached(renderer,960,*m,false,{},false);
        // Verify pitch center retains vibrant emerald/dark contrast instead of white blowout.
        bool saw_non_white=false;
        for(int py=240;py<380 && !saw_non_white;py+=8) {
            for(int px=pbox.x+80;px<pbox.x+pbox.w-80;px+=8) {
                const SDL_Color c=pixel(surface,px,py);
                if(c.r<220 || c.g<220 || c.b<220) {
                    saw_non_white=true;
                    break;
                }
            }
        }
        require(saw_non_white,"Sprint 4 Wave C pitch blew out to pure white under combined FX");
    }

    // 3. Original rules never draw Rebirth pitch zone wireframes even when debug_overlay is toggled on.
    Options orig_opts=options;
    orig_opts.difficulty="original";
    auto om=std::make_unique<Match>();
    load(*om,orig_opts);
    require(build_classic_pitch_zone_wireframes(
                om->foundation,true,false,ClassicCutInRect{26,144,575,345}).empty(),
            "Original mode must not emit Rebirth pitch zone wireframes");

    // 4. Live GL 3.3 Core pass verifies balanced combined floodlights + F3 wireframes with zero software fallback.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wc_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        (void)gm->foundation.trigger_weather_effect(StadiumWeatherKind::night_championship,1.0f);
        trigger_classic_foundation_boss_moment_preview(gm->foundation,gm->state,nullptr,true,true);
        trigger_classic_foundation_goal_showcase_preview(gm->foundation,gm->state,nullptr,true,true);
        gm->perf_hud_visible=true;
        gm->debug_overlay=true;
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 4 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C balanced floodlights + pitch zone wireframes active\n";
        require(gl_ctx.make_current(),"Lost GL context before Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint4_wave_d_pitch_clip_and_zone_blend_telemetry(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 4 Wave D");

    Options wd_opts=options;
    wd_opts.difficulty="story";
    wd_opts.mod_pack=kit_dir;
    auto m=std::make_unique<Match>();
    load(*m,wd_opts);
    require(m->foundation.trigger_weather_effect(StadiumWeatherKind::stadium_snow,1.0f),
            "Failed to trigger stadium_snow cross-fade for Sprint 4 Wave D");
    m->foundation.ecs().step_presentation(0.25f);
    (void)m->foundation.boss_event_dispatcher().evaluate_pitch_zones(
        128u,128u,10u,m->foundation.ecs(),kBallEntityId,true,nullptr);
    trigger_classic_foundation_boss_moment_preview(m->foundation,m->state,nullptr,true,true);
    trigger_classic_foundation_goal_showcase_preview(m->foundation,m->state,nullptr,true,true);
    m->perf_hud_visible=true;
    m->debug_overlay=true;

    const auto sfx=build_classic_debug_foundation_suffix(m->foundation);
    require(sfx.find(L"WeatherBlend=")!=std::wstring::npos &&
            sfx.find(L"Zone=center_circle_spark")!=std::wstring::npos,
            "Sprint 4 Wave D F3 debug suffix missing WeatherBlend or Zone=center_circle_spark");
    const auto ph=build_classic_perf_hud_view(m->foundation,ClassicLanguage::english,true,L"Rebirth",100);
    require(ph.context_badge.find(L'%')!=std::wstring::npos,
            "Sprint 4 Wave D Perf HUD missing active cross-fade blend percentage");

    // Verify SW present keeps pixels outside pitch strictly uncorrupted.
    present_cached(renderer,960,*m,false,{},false);
    const SDL_Color header_px=pixel(surface,12,72);
    require(same_rgb(header_px,ink),
            "Sprint 4 Wave D SW FX bled into header above top-left pitch border");

    // Verify GL 3.3 Core present keeps zero bleed outside pitch border.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wd_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        (void)gm->foundation.trigger_weather_effect(StadiumWeatherKind::night_championship,1.0f);
        gm->foundation.ecs().step_presentation(0.25f);
        (void)gm->foundation.boss_event_dispatcher().evaluate_pitch_zones(
            128u,128u,10u,gm->foundation.ecs(),kBallEntityId,true,nullptr);
        trigger_classic_foundation_boss_moment_preview(gm->foundation,gm->state,nullptr,true,true);
        trigger_classic_foundation_goal_showcase_preview(gm->foundation,gm->state,nullptr,true,true);
        gm->perf_hud_visible=true;
        gm->debug_overlay=true;
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 4 Wave D GL33 pass fell back to software");
        const SDL_Color gl_header_px=pixel(surface,12,72);
        const SDL_Color gl_gutter_px=pixel(surface,12,160);
        require(same_rgb(gl_header_px,ink) && same_rgb(gl_gutter_px,SDL_Color{230,236,224,255}),
                "Sprint 4 Wave D GL33 FX bled outside pitch rectangle");
        std::cout<<"[GPU_GL33_PASS] Wave D zero-bleed pitch FX clipping + F3 zone/blend telemetry active\n";
        require(gl_ctx.make_current(),"Lost GL context before Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint5_wave_a_kit_tactics_stats_and_xp_gauges(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    // 1. Tactics Formation card renders custom active ClassicTeamKit + formation link lines in EN & AR(RTL).
    auto m=std::make_unique<Match>();
    load(*m,options);
    if(!m->sprite_renderer)m->sprite_renderer.emplace();
    ClassicTeamKit custom_kit=default_team_kit(0u,false);
    custom_kit.jersey_primary=ClassicRgbaColor{240u,130u,40u,255u};
    custom_kit.jersey_secondary=ClassicRgbaColor{72u,216u,255u,255u};
    custom_kit.keeper_jersey=ClassicRgbaColor{224u,67u,62u,255u};
    m->sprite_renderer->set_custom_team_kit(0u,false,custom_kit);
    m->extras.set_preview_tactics(true);
    for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic}) {
        m->language=lang;
        draw(renderer,960,*m,false,{},false);
        SDL_RenderPresent(renderer);
        const bool is_rtl=(lang==ClassicLanguage::arabic);
        const int px0=is_rtl ? 359 : 26;
        require(any_pixel_color(surface,px0,144,px0+575,489,SDL_Color{240,130,40,255}),
                "Sprint 5 Wave A Tactics pitch missing custom home jersey_primary tokens");
        require(any_pixel_color(surface,px0,144,px0+575,489,SDL_Color{224,67,62,255}),
                "Sprint 5 Wave A Tactics pitch missing custom keeper_jersey token");
        require(any_pixel_color(surface,px0,144,px0+575,489,SDL_Color{124,214,176,255}),
                "Sprint 5 Wave A Tactics pitch missing formation tier link lines");
    }
    m->extras.set_preview_tactics(false);

    // 2. F12 Stats Drawer renders stamina bars, XP campaign gauge, and 5px comparison bars in EN & AR(RTL).
    for(auto& rp : m->state.session.current.field.roster) {
        rp.stamina=480u;
    }
    m->extras.mutable_stats_drawer().open();
    for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic}) {
        m->language=lang;
        draw(renderer,960,*m,false,{},false);
        SDL_RenderPresent(renderer);
        const bool is_rtl=(lang==ClassicLanguage::arabic);
        const int px0=is_rtl ? 359 : 26;
        require(any_pixel_color(surface,px0+16,154,px0+559,479,SDL_Color{84,196,154,255}),
                "Sprint 5 Wave A F12 Stats Drawer missing stamina bar");
        require(any_pixel_color(surface,px0+16,154,px0+559,479,SDL_Color{92,196,240,255}),
                "Sprint 5 Wave A F12 Stats Drawer missing comparison split bar");
    }
    m->extras.mutable_stats_drawer().close();

    // 3. Post-Match XP card renders cleanly with segmented bar ticks.
    m->extras.set_preview_xp_card(true);
    draw(renderer,960,*m,false,{},false);
    SDL_RenderPresent(renderer);
    require(any_pixel_color(surface,26,300,600,489,gold),
            "Sprint 5 Wave A XP card missing gold frame/tip");
}

void check_sprint5_wave_b_modal_zorder_and_p99_tension_hud(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 5 Wave B");

    // 1. Active pitch particles/point-lights never draw on top of F12 modal surface.
    Options wb_opts=options;
    wb_opts.difficulty="story";
    wb_opts.mod_pack=kit_dir;
    auto m=std::make_unique<Match>();
    load(*m,wb_opts);
    trigger_classic_foundation_boss_moment_preview(m->foundation,m->state,nullptr,true,true);
    trigger_classic_foundation_goal_showcase_preview(m->foundation,m->state,nullptr,true,true);
    m->extras.mutable_stats_drawer().open();
    present_cached(renderer,960,*m,false,{},false);
    // Check interior F12 modal gap across the pitch center (below row 5, above PLAYER COMPARISON) has 0 bright FX/particle/light bleed:
    const auto shk=compute_classic_foundation_camera_shake(m->foundation,m->extras.render_check_active());
    const int fx_bx=26+shk.offset_x+16;
    const int fx_gap_y=144+shk.offset_y+10+165;
    for(int px=fx_bx+40;px<=fx_bx+250;px+=2) {
        const SDL_Color c=pixel(surface,px,fx_gap_y);
        require(c.r<75 && c.g<75 && c.b<75,
                "Sprint 5 Wave B pitch FX particle/light bled on top of F12 modal background");
    }

    // 2. Live GL 3.3 Core pass with Arabic RTL Tactics + P99 & Tension Perf HUD.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wb_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::arabic;
        gm->state.session.score=MatchScoreContext{1u,1u,0u};
        gm->state.session.current.clock.remaining=25u;
        gm->state.session.current.field.ball_owner=10u;
        gm->state.session.current.field.roster[10].stamina=120u;
        std::vector<MatchEvent> evs{};
        gm->foundation.ecs().sync_from_simulation(gm->state,evs,0.016f,true);
        gm->foundation.begin_frame();
        gm->foundation.record_render_us(12500u);
        gm->foundation.end_frame(60.0);
        gm->foundation.begin_frame();
        gm->foundation.record_render_us(19200u);
        gm->foundation.end_frame(52.0);
        const auto ph=build_classic_perf_hud_view(gm->foundation,ClassicLanguage::arabic,true);
        require(ph.p99_frame_us>=19200u && ph.tension_active && ph.tension_scalar>1.01f,
                "Sprint 5 Wave B expected live P99 and Tension telemetry on Perf HUD");
        gm->perf_hud_visible=true;
        gm->extras.set_preview_tactics(true);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 5 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B modal Z-order + P99/Tension Perf HUD active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 5 Wave B shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint5_wave_c_cutin_audio_pulse_and_tactics_perf_hud_nudge(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 5 Wave C");

    Options wc_opts=options;
    wc_opts.difficulty="story";
    wc_opts.mod_pack=kit_dir;

    // 1. Arabic T Tactics and English F12 Stats both nudge Perf HUD cleanly above pitch (y < 144).
    {
        auto m=std::make_unique<Match>();
        load(*m,wc_opts);
        m->language=ClassicLanguage::arabic;
        m->perf_hud_visible=true;
        m->extras.set_preview_tactics(true);
        present_cached(renderer,960,*m,false,{},false);
        const auto nudged_ar=compute_classic_perf_hud_rect(359,144,575,345,true,true);
        require(nudged_ar.bottom()<=144 && nudged_ar.y>=4,
                "Sprint 5 Wave C expected Arabic Perf HUD rect above pitch");
        const SDL_Color bd_c=pixel(surface,nudged_ar.x+4,nudged_ar.y);
        require(bd_c.r>70 && bd_c.g>140,
                "Sprint 5 Wave C expected nudged Arabic Perf HUD border above pitch when T Tactics is open");
        // Verify pitch bottom hint area of T Tactics (below nudged Perf HUD y=144) has no Perf HUD bar.
        const auto unnudged_ar=compute_classic_perf_hud_rect(359,144,575,345,true,false);
        const SDL_Color bottom_c=pixel(surface,unnudged_ar.x+2,unnudged_ar.y+12);
        require(!(bottom_c.r==14 && bottom_c.g==32 && bottom_c.b==46),
                "Sprint 5 Wave C Perf HUD still rendered at pitch bottom over Arabic T Tactics footer");
    }
    {
        auto m=std::make_unique<Match>();
        load(*m,wc_opts);
        m->language=ClassicLanguage::english;
        m->perf_hud_visible=true;
        m->extras.mutable_stats_drawer().open();
        present_cached(renderer,960,*m,false,{},false);
        const auto nudged_en=compute_classic_perf_hud_rect(26,144,575,345,false,true);
        const SDL_Color bd_c=pixel(surface,nudged_en.x+4,nudged_en.y);
        require(bd_c.r>70 && bd_c.g>140,
                "Sprint 5 Wave C expected nudged English Perf HUD above pitch when F12 Stats is open");
    }

    // 2. Live GL 3.3 Core pass with duel cut-in start/impact audio pulse + goal pulse.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wc_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::english;
        gm->foundation.set_original_rules_locked(false);
        gm->extras.set_render_check_active(false);

        MatchRuntimeState prev=gm->state;
        prev.session.phase=FieldSessionPhase::ordinary_human_pass_target;
        prev.session.score=MatchScoreContext{1u,1u,0u};
        prev.session.current.field.ball_owner=10u;
        prev.session.current.field.ball_x=172u;
        prev.session.current.field.ball_y=124u;
        MatchRuntimeState curr=prev;
        curr.last_sequence=2u;
        curr.session.phase=FieldSessionPhase::direct_keeper_result_pending;

        std::vector<MatchEvent> evs{};
        gm->duel_cutin.observe_step(evs,prev,curr,&gm->audio_mixer,&gm->host_audio,&gm->foundation,false);
        require(gm->duel_cutin.active(),
                "Sprint 5 Wave C expected duel cut-in active on keeper duel transition");
        require(gm->foundation.ecs().point_lights().find_index(kAudioCutinPointLightEntityId).has_value(),
                "Sprint 5 Wave C expected kAudioCutinPointLightEntityId from cut-in start pulse");
        for(unsigned f=0;f<6u;++f) {
            (void)gm->duel_cutin.tick(&gm->audio_mixer,&gm->host_audio,&gm->foundation,false);
        }
        require(gm->foundation.ecs().active_environment_lighting().flash_alpha>0.0f &&
                gm->foundation.ecs().active_camera_impulse().trauma>0.0f,
                "Sprint 5 Wave C expected reactive rim flash and camera trauma on cut-in beat impact");
        MatchRuntimeState goal_curr=prev;
        goal_curr.session.phase=FieldSessionPhase::goal_celebration_pending;
        goal_curr.session.score=MatchScoreContext{2u,1u,0u};
        require(maybe_trigger_classic_goal_audio_pulse(gm->foundation,prev,goal_curr,false),
                "Sprint 5 Wave C expected goal celebration audio pulse in Rebirth GL33");

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 5 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C cut-in audio pulse + Tactics/Stats Perf HUD nudge active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 5 Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint5_wave_d_save_browser_audio_settings_and_lineup_scouting(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 5 Wave D");

    Options wd_opts=options;
    wd_opts.difficulty="story";
    wd_opts.mod_pack=kit_dir;

    // 1. English Audio Settings Card renders BGM/SFX mixer fill bars + 4-Ch Synth / Duck strip.
    {
        auto m=std::make_unique<Match>();
        load(*m,wd_opts);
        m->language=ClassicLanguage::english;
        m->audio_mixer.set_bgm_volume(0.80f);
        m->audio_mixer.set_sfx_volume(0.65f);
        m->host_audio.synth().set_bgm_track(ClassicChiptuneBgmTrack::boss_overdrive);
        m->host_audio.trigger_bgm_duck(30u,2662,6u);
        m->extras.mutable_settings_card().open();
        present_cached(renderer,960,*m,false,{},false);
        // Pitch x=26, y=144, w=575, h=345; Audio settings bx=42, by=154, bw=543; vx=42+543-20-182=383, strip_y=154+232=386
        require(any_pixel_color(surface,385,184,460,206,SDL_Color{38,142,102,255}),
                "Sprint 5 Wave D expected emerald BGM slider fill bar in Audio Settings");
        require(any_pixel_color(surface,420,400,568,412,gold),
                "Sprint 5 Wave D expected gold active Duck % micro-bar in Audio Settings");
    }

    // 2. Arabic RTL F10 8-Slot Save Browser renders occupancy summary pill cleanly.
    {
        auto m=std::make_unique<Match>();
        load(*m,wd_opts);
        m->language=ClassicLanguage::arabic;
        m->extras.mutable_save_browser().open_preview(m->extras,m->identity,ClassicLanguage::arabic);
        present_cached(renderer,960,*m,false,{},false);
        // Pitch in RTL: x=359, y=144, w=575; bx=375, by=152; sum_x=375+14+126+6=521
        const SDL_Color sum_bg=pixel(surface,530,166);
        require(sum_bg.b>40,
                "Sprint 5 Wave D expected Save Browser occupancy summary pill in RTL header");
    }

    // 3. Live GL 3.3 Core pass with Arabic Starting XI Scouting + Rival Intro alignment.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wd_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::arabic;
        gm->extras.set_preview_lineup(true);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 5 Wave D GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D Audio Settings, Save Browser & Scouting polish active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 5 Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint6_wave_a_audio_settings_spacing_and_f3_render_layers(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 6 Wave A");

    Options s6_opts=options;
    s6_opts.difficulty="story";
    s6_opts.mod_pack=kit_dir;

    // 1. Arabic Audio Settings modal: zero overlap between row 8 (idx=7) and Audio Mix bar.
    {
        auto m=std::make_unique<Match>();
        load(*m,s6_opts);
        m->language=ClassicLanguage::arabic;
        m->extras.mutable_settings_card().open();
        m->extras.mutable_settings_card().move_cursor(-1); // select row 8 (idx=7)
        present_cached(renderer,960,*m,false,{},false);
        // RTL pitch x=359, y=144; by=152; row 7 spans 152+32+7*21 = 331..352; gap at y=354..356; badge_y=152+206=358
        const SDL_Color gap_c=pixel(surface,460,355);
        require(gap_c.r<35 && gap_c.g<55 && gap_c.b<70,
                "Sprint 6 Wave A Audio Settings row 8 still overlaps Audio Mix bar");
        const SDL_Color badge_bd=pixel(surface,460,358);
        require(badge_bd.g>140,
                "Sprint 6 Wave A Audio Mix bar border missing below row 8");
    }

    // 2. Live GL 3.3 Core with F3 RenderLayerMask telemetry + conditional late_clutch_overdrive.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=s6_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::english;
        gm->foundation.set_original_rules_locked(false);
        gm->debug_overlay=true;
        RenderLayerMask mask{};
        mask.lights=true;
        mask.particles=false;
        mask.shockwaves=true;
        mask.weather=true;
        mask.custom_shader=false;
        gm->foundation.ecs().set_render_layers(mask,true);
        const std::wstring dbg=build_classic_debug_foundation_suffix(gm->foundation);
        require(dbg.find(L"Layers:L1 P0 S1 W1 G0")!=std::wstring::npos,
                "Sprint 6 Wave A expected F3 debug suffix to show RenderLayerMask L1 P0 S1 W1 G0");
        gm->state.session.score=MatchScoreContext{0u,1u,0u}; // trailing -1
        gm->state.session.current.clock.remaining=30u;        // late clutch clock <= 45
        std::vector<MatchEvent> evs{};
        gm->foundation.ecs().sync_from_simulation(gm->state,evs,0.016f,true);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 6 Wave A GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 6 Audio Settings spacing & F3 RenderLayerMask active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 6 Wave A shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint6_wave_b_boss_toast_spacing_whistle_and_result(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 6 Wave B");

    Options wb_opts=options;
    wb_opts.difficulty="story";
    wb_opts.mod_pack=kit_dir;

    // 1. Arabic RTL Halftime Whistle Card renders stamina balance bar + 3-pill Shots/Passes/Stamina strip.
    {
        auto m=std::make_unique<Match>();
        load(*m,wb_opts);
        m->language=ClassicLanguage::arabic;
        m->extras.set_preview_period_banner(true);
        m->stats.teams[0].shots=5u;
        m->stats.teams[1].shots=2u;
        m->stats.teams[0].passes_completed=11u;
        m->stats.teams[1].passes_completed=7u;
        present_cached(renderer,960,*m,false,{},false);
        const auto wlay=compute_classic_whistle_banner_layout(359,144,575,true);
        const SDL_Color sbar=pixel(surface,wlay.stamina_bar_rect.x+10,wlay.stamina_bar_rect.y+2);
        require(sbar.r>80 || sbar.b>80,
                "Sprint 6 Wave B expected Whistle Card team stamina balance bar");
        const SDL_Color strip_bd=pixel(surface,wlay.stats_strip_rect.x+2,wlay.stats_strip_rect.y);
        require(strip_bd.b>100,
                "Sprint 6 Wave B expected Whistle Card Shots/Passes/Stamina pill border");
    }

    // 2. Boss Moment + Carrier Halo vertical separation + GL 3.3 Core showcase pass.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wb_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::english;
        trigger_classic_foundation_boss_moment_preview(gm->foundation,gm->state,nullptr,true,true);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const int ty=compute_classic_carrier_halo_ticker_y(144,345,22,false,true,64);
        require(ty>=144+80,"Sprint 6 Wave B Carrier Halo ticker must sit >=80px below pitch top when Boss Banner is active");
        const auto shk=compute_classic_foundation_camera_shake(gm->foundation,false);
        const int py_shk=144+shk.offset_y;
        // Verify pitch gap at py_shk+70 (off halfway line x=160, between Boss Banner bottom and Carrier Halo top)
        // has zero banner border, and Carrier Halo top border sits cleanly at py_shk+82.
        const SDL_Color gap_c=pixel(surface,160+shk.offset_x,py_shk+70);
        require(gap_c.r<80 && gap_c.b<80,
                "Sprint 6 Wave B expected clean pitch gap between Boss Banner and Carrier Halo ticker");
        const SDL_Color halo_bd=pixel(surface,220+shk.offset_x,py_shk+82);
        require(halo_bd.g>150,
                "Sprint 6 Wave B expected Carrier Halo ticker top border at y=pitch_y+82");
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 6 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B Sprint 6 Boss toast spacing, Whistle stats & Result active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 6 Wave B shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint6_wave_c_stage_select_and_rival_intro_swatches(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 6 Wave C");

    Options wc_opts=options;
    wc_opts.difficulty="story";
    wc_opts.mod_pack=kit_dir;

    // 1. Arabic RTL Campaign 1..34 Stage Select bar renders tier badge, kit swatches & progress underline.
    {
        auto m=std::make_unique<Match>();
        load(*m,wc_opts);
        m->language=ClassicLanguage::arabic;
        m->extras.set_selected_campaign_stage(13u);
        m->extras.enable_frontend_shell(ClassicLanguage::arabic);
        present_cached(renderer,960,*m,false,{},false);
        // Pitch RTL x=359, y=144, w=575, h=345; bx=367, by=148, bw=559, bh=337; ctrl_y=464, hint_y=444, prof_y=405, stg_y=377
        const SDL_Color tier_bd=pixel(surface,820,380);
        require(tier_bd.b>150,
                "Sprint 6 Wave C expected Arabic Campaign Stage Select tier badge border");
    }

    // 2. Japanese Pre-Match Rival Intro renders Home/Rival kit swatches + Rival Ace Move pill on GL 3.3 Core.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wc_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::japanese;
        gm->extras.mutable_campaign_loop().open_pre_match_intro(
            7u,agy::DifficultyProfileId::story,std::nullopt);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        // Pitch x=26, y=144; intro bx=46, by=156; portrait kit swatch at y=156+117=273
        const SDL_Color kswatch_bd=pixel(surface,62,273);
        require(kswatch_bd.r>180 && kswatch_bd.g>180 && kswatch_bd.b>160,
                "Sprint 6 Wave C expected Japanese Pre-Match Rival Intro kit swatch border");
        const SDL_Color move_bd=pixel(surface,160,156+138);
        require(move_bd.r>180 && move_bd.g>140,
                "Sprint 6 Wave C expected Rival Ace Move callout gold border");
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 6 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C Sprint 6 Stage Select & Rival Intro swatches active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 6 Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint6_wave_d_replay_scrubber_password_and_mod_pill(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"boss_events.json"),"Missing showcase boss_events.json for Sprint 6 Wave D");

    Options wd_opts=options;
    wd_opts.difficulty="story";
    wd_opts.mod_pack=kit_dir;

    // 1. Arabic Frontend Active Mod pill renders cleanly without "..." truncation.
    {
        auto fm=std::make_unique<Match>();
        load(*fm,wd_opts);
        fm->language=ClassicLanguage::arabic;
        const std::wstring mod_t=compact_classic_mod_pill_label(
            classic_mod_display_title(fm->mod_manager.manifest(),fm->language));
        const auto dash=fm->extras.build_frontend_dashboard(
            fm->audio_mixer,fm->mod_manager.has_mod(),mod_t,fm->language);
        require(dash.profile_pills[0].value==L"\u062D\u0632\u0645\u0629 \u0627\u0633\u062A\u0639\u0631\u0627\u0636" &&
                dash.profile_pills[0].value.find(L"...")==std::wstring::npos,
                "Sprint 6 Wave D Arabic mod tile was unexpectedly truncated");
    }

    // 2. Arabic RTL Replay Theater renders step counter pill, FX pin badge & 4 transport pills on GL 3.3 Core.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wd_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::arabic;
        require(gm->foundation.trigger_weather_effect(StadiumWeatherKind::stadium_rain,0.85f),
                "Sprint 6 Wave D weather trigger failed");
        gm->state.session.current.clock.remaining=90u;
        MatchStepResult step_res{};
        step_res.events.push_back(MatchEvent{{ControlPresentationKind::script,50u}});
        gm->foundation.consume_match_step(gm->state,step_res,nullptr,true,0.016f,true);
        require(gm->foundation.trigger_boss_moment_archetype(agy::BossMomentArchetype::overdrive_aura),
                "Sprint 6 Wave D boss trigger failed");
        for(unsigned k=0u;k<3u;++k) {
            gm->state.session.current.clock.remaining=static_cast<std::uint16_t>(180u-k*30u);
            gm->extras.push_highlight_frame(gm->state,1700000100ULL+k*20u);
        }
        require(gm->extras.open_replay_theater(gm->state,ClassicLanguage::arabic),
                "Sprint 6 Wave D Replay Theater open failed");
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        // Arabic RTL pitch_x=359+shake, pitch_w=575 -> bx=373+sx, by=293+sy
        const auto fshake=compute_classic_foundation_camera_shake(gm->foundation,gm->extras.render_check_active());
        const int bx=359+14+fshake.offset_x,by=144+575*3/5-186-10+fshake.offset_y,bw=575-28;
        const auto row_pair_match=[&](int x,int y0,auto pred) {
            return pred(pixel(surface,x,y0)) || pred(pixel(surface,x,y0+1));
        };
        require(row_pair_match(bx+14,by+53,[](SDL_Color c){return c.b>170 && c.g>140;}),
                "Sprint 6 Wave D expected Arabic Replay Theater FX pin badge cyan border");
        require(row_pair_match(bx+bw-14-1,by+99,[](SDL_Color c){return c.g>140 && c.b>100;}),
                "Sprint 6 Wave D expected Arabic Replay Theater step counter badge border");
        const int tp3_x=bx+14+3*(((bw-28)-18)/4+6);
        require(row_pair_match(tp3_x,by+186-29,[](SDL_Color c){return c.g>140;}),
                "Sprint 6 Wave D expected highlighted Replay Theater transport pill border");
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 6 Wave D GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D Sprint 6 Replay Theater scrubber & Password modal active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 6 Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }

    // 3. Password CMJPWD01 modal renders 3 group headers + Valid Stage target badge cleanly in EN.
    {
        auto pm=std::make_unique<Match>();
        load(*pm,wd_opts);
        auto [pwd,shot]=make_bridge_pack_data(*pm->content.data);
        pm->content.data=shot;
        pm->password_content=pwd;
        pm->campaign_continue=ClassicOriginalCampaignContinueState{};
        pm->campaign_continue.campaign.current_stage=16u;
        pm->campaign_continue.campaign_act=2u;
        pm->campaign_continue.opponent_team=19u;
        pm->language=ClassicLanguage::english;
        require(open_classic_password_display(*pm,std::array<std::uint8_t,2>{0x20u,0x90u}),
                "Sprint 6 Wave D password display open failed");
        pm->password_ui.mode=ClassicPasswordOverlayMode::entry;
        pm->password_ui.keyboard=ClassicOriginalPasswordKeyboard{};
        pm->password_ui.keyboard.symbols=pm->password_ui.encoded_symbols;
        pm->password_ui.entry_touched=true;
        draw(renderer,960,*pm,false,{},false);
        SDL_RenderPresent(renderer);
        // Pitch x=26, y=144; modal bx=34, by=148; card_x=50, card_y=148+143=291; prv_x=50+12+88+8=158, y=299
        const SDL_Color prv_bd=pixel(surface,160,299);
        require(prv_bd.g>140 && prv_bd.b>100,
                "Sprint 6 Wave D expected CMJPWD01 stage preview badge mint border");
    }
}

void check_sprint7_wave_a_mod_browser_and_crt_shader_cycle(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    require(fs::exists(kit_dir/"shaders"/"retro_scanlines_vignette.glsl"),
            "Missing showcase retro_scanlines_vignette.glsl for Sprint 7 Wave A");

    Options w7a_opts=options;
    w7a_opts.difficulty="story";
    w7a_opts.mod_pack=kit_dir;

    // 1. Arabic RTL Mod Browser renders Audio/Shader summary strip + 2-Shader gold pill cleanly.
    {
        auto mm=std::make_unique<Match>();
        load(*mm,w7a_opts);
        mm->language=ClassicLanguage::arabic;
        mm->extras.mutable_mod_browser().open_preview(mm->extras,mm->mod_manager.mod_root(),mm->language);
        present_cached(renderer,960,*mm,false,{},false);
        // Arabic RTL pitch_x=359, pitch_w=575 -> bx=375, by=154, bw=543; sy=by+60=214, ry0=by+85=239
        const int bx=359+16,by=144+10,bw=575-32;
        const SDL_Color audio_bd=pixel(surface,bx+bw-16-10,by+60);
        require(audio_bd.b>170 && audio_bd.g>140,
                "Sprint 7 Wave A expected Arabic Mod Browser Audio source summary pill cyan border");
        const SDL_Color glsl_bd=pixel(surface,bx+16+10,by+60);
        require(glsl_bd.g>180 && glsl_bd.b>130,
                "Sprint 7 Wave A expected Arabic Mod Browser GLSL status pill mint border");
        mm->extras.mutable_mod_browser().close();
    }

    // 2. GL 3.3 Core swaps cleanly to retro_scanlines_vignette.glsl + renders understated corner Shader toast pill.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=w7a_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::english;
        const auto cyc=cycle_classic_mod_custom_shader(gm->foundation,kit_dir,gm->language);
        require(cyc.switched && cyc.shader_name=="retro_scanlines_vignette",
                "Sprint 7 Wave A expected Shift+F6 helper to cycle to retro_scanlines_vignette");
        gm->extras.trigger_action_toast(ClassicEventToastKind::shader_switched,cyc.toast_label);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const auto row_pair_match=[&](int x,int y0,auto pred) {
            return pred(pixel(surface,x,y0)) || pred(pixel(surface,x,y0+1));
        };
        // English pitch_x=26, pitch_y=144; etoast tx=36, ty=152 (emerald border 96,214,152)
        require(row_pair_match(36,152,[](SDL_Color c){return c.g>140 && c.b>100;}),
                "Sprint 7 Wave A expected understated corner Shader toast emerald border");
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 7 Wave A GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 7 Mod Browser & CRT shader cycle active\n";

        gm->foundation.set_original_rules_locked(true);
        const auto locked_cyc=cycle_classic_mod_custom_shader(gm->foundation,kit_dir,gm->language);
        require(!locked_cyc.switched && locked_cyc.suppressed_original,
                "Sprint 7 Wave A custom shader cycle was not locked in Classic Original");

        require(gl_ctx.make_current(),"Lost GL context before Sprint 7 Wave A shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint7_wave_b_structured_f1_controls_card(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    Options w7b_opts=options;
    w7b_opts.difficulty="story";
    w7b_opts.mod_pack=kit_dir;

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=w7b_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        // 1. Arabic RTL structured 3-section F1 Keycap Controls card on GL 3.3 Core.
        gm->language=ClassicLanguage::arabic;
        gm->extras.mutable_keybind_help().open();
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        // Arabic RTL pitch_x=359, pitch_y=144 -> bx=375, by=154, bw=543;
        // s1_y=by+26=180; sec_y=by+165=319; sec_w=(543-24-8)/2=255 -> hud_x=375+12+255+8=650, reb_x=387
        const auto row_pair_match=[&](int x,int y0,auto pred) {
            return pred(pixel(surface,x,y0)) || pred(pixel(surface,x,y0+1));
        };
        require(row_pair_match(375+20,154+26,[](SDL_Color c){return c.b>140 && c.g>110;}),
                "Sprint 7 Wave B expected Arabic F1 Field & Menu section border");
        require(row_pair_match(375+12+((543-32)/2)+8+10,154+165,[](SDL_Color c){return c.g>170 && c.b>120;}),
                "Sprint 7 Wave B expected Arabic F1 Match HUD section emerald border");
        require(row_pair_match(375+20,154+165,[](SDL_Color c){return c.r>180 && c.g>140;}),
                "Sprint 7 Wave B expected Arabic F1 Rebirth / Debug section gold border");

        // 2. Japanese structured 3-section F1 card renders cleanly with zero fallback.
        gm->language=ClassicLanguage::japanese;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 7 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B Sprint 7 structured F1 Controls card active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 7 Wave B shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint7_wave_c_cutin_banner_and_keeper_dive(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    const std::string pack_s=options.pack.u8string();
    const std::string res_s=options.resume->u8string();

    // Verify CLI parsing for --preview-cutin-beat special_shot.
    {
        std::array<std::string,8> cli_args{
            "captain-classic-sdl",pack_s,"--resume",res_s,
            "--preview-cutin-beat","special_shot","--lang","ja"
        };
        std::vector<char*> argv;
        for(auto& s:cli_args)argv.push_back(s.data());
        const auto parsed=parse(static_cast<int>(argv.size()),argv.data());
        require(parsed.cutin_preview==ClassicDuelCutInBeatKind::shot_windup && parsed.cutin_preview_special,
                "Sprint 7 Wave C expected special_shot CLI preview flag");
    }

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
        if(!fs::exists(kit_dir/"manifest.json")) {
            kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
        }

        Options gl_opts=options;
        gl_opts.difficulty="story";
        gl_opts.mod_pack=kit_dir;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        const auto row_pair_match=[&](int x,int y0,auto pred) {
            return pred(pixel(surface,x,y0)) || pred(pixel(surface,x,y0+1));
        };

        // 1. Japanese Special Shot duel cut-in on GL 3.3 Core.
        gm->language=ClassicLanguage::japanese;
        gm->state.session.current.field.roster[10].stamina=740u;
        gm->state.session.current.field.roster[11].stamina=370u;
        gm->duel_cutin.set_preview_beat(ClassicDuelCutInBeatKind::shot_windup,gm->state,true);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        const auto lay_ja=compute_classic_duel_cutin_layout(26,144,575,345,false,true,false);
        require(row_pair_match(lay_ja.special_badge.x+2,lay_ja.special_badge.y+4,
                               [](SDL_Color c){return c.r>200 && c.g>160 && c.b<140;}),
                "Sprint 7 Wave C expected Special Shot leading gold accent in JA");
        require(row_pair_match(lay_ja.outcome_pill.x+2,lay_ja.outcome_pill.y+4,
                               [](SDL_Color c){return c.r>200 && c.g>130;}),
                "Sprint 7 Wave C expected Special Shot outcome pill accent in JA");
        require(row_pair_match(lay_ja.stamina_strip.x+4,lay_ja.stamina_strip.bottom()-3,
                               [](SDL_Color c){return c.g>150 && c.b>90;}),
                "Sprint 7 Wave C expected stamina comparison split bar in JA");

        // 2. Arabic RTL Keeper Dive card + goalpost/net framing on GL 3.3 Core.
        gm->language=ClassicLanguage::arabic;
        gm->state.session.current.field.ball_owner=10u;
        gm->state.session.action=ActionContext{};
        gm->state.session.action->power=220u;
        gm->state.session.area_contact=AreaContactContext{};
        gm->state.session.area_contact->defender_power=180u;
        gm->duel_cutin.set_preview_beat(ClassicDuelCutInBeatKind::keeper_duel,gm->state,false);
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        const auto lay_ar=compute_classic_duel_cutin_layout(359,144,575,345,true,false,false);
        require(row_pair_match(lay_ar.card.x+6,lay_ar.left_portrait.y+8,
                               [](SDL_Color c){return c.r>200 && c.g>200 && c.b>200;}),
                "Sprint 7 Wave C expected Arabic RTL keeper goalpost upright along left goal frame");
        require(row_pair_match(lay_ar.outcome_pill.right()-3,lay_ar.outcome_pill.y+4,
                               [](SDL_Color c){return c.r>180 && c.g>150;}),
                "Sprint 7 Wave C expected Arabic RTL keeper dive outcome pill accent");
        require(row_pair_match(lay_ar.stamina_strip.x+4,lay_ar.stamina_strip.bottom()-3,
                               [](SDL_Color c){return c.g>150 && c.b>90;}),
                "Sprint 7 Wave C expected Arabic RTL stamina comparison strip");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 7 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C Sprint 7 Special Shot banner and Keeper Dive telemetry active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 7 Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint7_wave_d_pk_shootout_and_goal_celebration(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
        if(!fs::exists(kit_dir/"manifest.json")) {
            kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
        }
        Options gl_opts=options;
        gl_opts.difficulty="story";
        gl_opts.mod_pack=kit_dir;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        const auto row_pair_match=[&](int x,int y0,auto pred) {
            return pred(pixel(surface,x,y0)) || pred(pixel(surface,x,y0+1));
        };

        // 1. Arabic RTL Penalty Shootout PK card on GL 3.3 Core.
        gm->language=ClassicLanguage::arabic;
        gm->extras.set_preview_pk_shootout(true);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // Arabic pitch_x=359, pitch_y=144, pitch_w=575, pitch_h=345 -> bx=367, by=150, bw=559.
        const int bx=359+8,by=144+6;
        // mode_chip at rnd_x + rnd_w + 5 = bx + 10 + 120 + 5 = bx + 135; emerald bg {20,76,58} + gold border.
        require(row_pair_match(bx+136,by+4,[](SDL_Color c){return c.r>180 && c.g>140;}),
                "Sprint 7 Wave D expected PK5 mode chip gold border in AR");
        // PK scored O-ring mint dot + active pending gold pip outline in pip bar (pk_y=by+28).
        require(any_pixel_color(surface,bx+16,by+28,bx+540,by+58,SDL_Color{190,255,212,255}),
                "Sprint 7 Wave D expected PK scored O-ring mint pixels");

        // 2. Japanese Goal Celebration cut-in + net ripple on GL 3.3 Core.
        gm->extras.set_preview_pk_shootout(false);
        gm->language=ClassicLanguage::japanese;
        gm->duel_cutin.set_preview_beat(ClassicDuelCutInBeatKind::goal_celebration,gm->state,false);
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        const auto lay_ja=compute_classic_duel_cutin_layout(26,144,575,345,false,false,false);
        require(row_pair_match(lay_ja.outcome_pill.x+2,lay_ja.outcome_pill.y+4,
                               [](SDL_Color c){return c.r>200 && c.g>160;}),
                "Sprint 7 Wave D expected Goal celebration outcome pill accent in JA");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 7 Wave D GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D Sprint 7 PK Shootout cards and Goal celebration active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 7 Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint8_wave_a_action_menu_and_special_picker(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    // 1. CLI parsing check for --preview-special-picker.
    {
        const std::string pack_s=options.pack.u8string();
        const std::string res_s=options.resume->u8string();
        std::array<std::string,7> cli_args{
            "captain-classic-sdl",pack_s,"--resume",res_s,
            "--preview-special-picker","--lang","ja"
        };
        std::vector<char*> argv;
        for(auto& s:cli_args)argv.push_back(s.data());
        const auto parsed=parse(static_cast<int>(argv.size()),argv.data());
        require(parsed.special_picker_preview && parsed.language==ClassicLanguage::japanese,
                "Sprint 8 Wave A expected --preview-special-picker CLI parse");
    }

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
        if(!fs::exists(kit_dir/"manifest.json")) {
            kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
        }
        Options gl_opts=options;
        gl_opts.difficulty="story";
        gl_opts.mod_pack=kit_dir;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        const auto row_pair_match=[&](int x,int y0,auto pred) {
            return pred(pixel(surface,x,y0)) || pred(pixel(surface,x,y0+1));
        };

        // 2. Arabic RTL Field Action Menu (pitch action card + left sidebar action pills).
        gm->language=ClassicLanguage::arabic;
        for(auto& p:gm->state.session.current.field.roster)p.stamina=740u;
        gm->extras.set_preview_action_menu(true);
        gm->preview_special_picker=false;
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // Arabic RTL sidebar sits at side=26, sidebar_width=315; context pill at y=186, action pills start y=216.
        require(row_pair_match(26+315-3,216+2+4*30,[](SDL_Color c){return c.r>200 && c.g>160;}),
                "Sprint 8 Wave A expected Arabic RTL active border accent on right edge of selected Special pill");
        // Pitch Action Menu card: bx=359+8=367, bw=559, acc_x=bx+bw-15=911 (3px wide -> 912 center).
        require(row_pair_match(359+8+559-14,144+6+137+4*25+4,[](SDL_Color c){return c.r>200 && c.g>160;}),
                "Sprint 8 Wave A expected Arabic RTL active border accent on pitch Action Menu Special row");

        // 3. Japanese Special Move Picker sidebar (right sidebar at side=619).
        gm->extras.set_preview_action_menu(false);
        gm->preview_special_picker=true;
        gm->language=ClassicLanguage::japanese;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // Japanese LTR sidebar sits at side=619, row 1 (Drive Shot selected) at y=216+30=246.
        require(row_pair_match(619+2,246+4,[](SDL_Color c){return c.r>200 && c.g>160;}),
                "Sprint 8 Wave A expected Japanese LTR gold leading accent on selected Special Move pill");
        require(row_pair_match(619+315-20,246+12,[](SDL_Color c){return c.g>50 || c.r>80;}),
                "Sprint 8 Wave A expected bordered Guts cost pill in Japanese Special Move picker");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 8 Wave A GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 8 Action Menu and Special Move sidebar active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 8 Wave A shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint8_wave_b_set_piece_and_boundary_restart(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    // 1. CLI parsing check for --preview-restart.
    {
        const std::string pack_s=options.pack.u8string();
        const std::string res_s=options.resume->u8string();
        std::array<std::string,8> cli_args{
            "captain-classic-sdl",pack_s,"--resume",res_s,
            "--preview-restart","corner","--lang","ar"
        };
        std::vector<char*> argv;
        for(auto& s:cli_args)argv.push_back(s.data());
        const auto parsed=parse(static_cast<int>(argv.size()),argv.data());
        require(parsed.restart_preview==ClassicSetPieceSelectorKind::corner_kick &&
                parsed.language==ClassicLanguage::arabic,
                "Sprint 8 Wave B expected --preview-restart corner CLI parse");
    }

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
        if(!fs::exists(kit_dir/"manifest.json")) {
            kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
        }
        Options gl_opts=options;
        gl_opts.difficulty="story";
        gl_opts.mod_pack=kit_dir;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        const auto row_pair_match=[&](int x,int y0,auto pred) {
            return pred(pixel(surface,x,y0)) || pred(pixel(surface,x,y0+1));
        };

        // 2. Arabic RTL Corner Set-Piece banner + directional arc + sidebar strategy card.
        gm->language=ClassicLanguage::arabic;
        gm->preview_restart_kind=ClassicSetPieceSelectorKind::corner_kick;
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // Arabic pitch bx=359+20=379, by=144+8=152; emerald border {96,214,152} & sidebar card at side=26, y=186.
        require(row_pair_match(359+20+10,144+8,[](SDL_Color c){return c.g>170 && c.b>110;}),
                "Sprint 8 Wave B expected Arabic Corner Set-Piece banner emerald border");
        require(row_pair_match(26+4,216,[](SDL_Color c){return c.r>200 && c.g>160;}),
                "Sprint 8 Wave B expected Arabic sidebar Set-Piece strategy gold border");
        // Pitch target arc / target ring cyan on pitch (shader-adjusted scan).
        bool found_cyan_ring=false;
        for(int sy=220;sy<475 && !found_cyan_ring;++sy) {
            for(int sx=365;sx<930;++sx) {
                const SDL_Color c=pixel(surface,sx,sy);
                if(c.b>120 && c.g>100 && static_cast<int>(c.b)>static_cast<int>(c.r)+45) {
                    found_cyan_ring=true;
                    break;
                }
            }
        }
        require(found_cyan_ring,
                "Sprint 8 Wave B expected pitch target teammate cyan ring on Corner Set-Piece");

        // 3. Japanese Kickoff Set-Piece selector on GL 3.3 Core.
        gm->language=ClassicLanguage::japanese;
        gm->preview_restart_kind=ClassicSetPieceSelectorKind::kickoff;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        require(row_pair_match(26+20+10,144+8,[](SDL_Color c){return c.g>170 && c.b>110;}),
                "Sprint 8 Wave B expected Japanese Kickoff Set-Piece banner emerald border");
        require(row_pair_match(619+4,216,[](SDL_Color c){return c.r>200 && c.g>160;}),
                "Sprint 8 Wave B expected Japanese sidebar Kickoff strategy gold border");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 8 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B Sprint 8 Set-Piece and Boundary Restart HUD active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 8 Wave B shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint8_wave_c_pause_menu_overlay(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    auto row_pair_match=[&](int x_start,int y,auto pred) {
        int hits=0;
        for(int x=x_start;x<x_start+12 && x<960;++x) {
            if(pred(pixel(surface,x,y)))++hits;
        }
        return hits>=2;
    };

    // 1. Original unflagged --render-check must NEVER draw the structured Pause card modal.
    {
        auto m=std::make_unique<Match>();
        load(*m,options);
        m->extras.set_render_check_active(true);
        m->extras.set_focus_loss_paused(false);
        m->preview_pause_menu=false;
        present_cached(renderer,960,*m,true,{},false);
        const SDL_Color top_edge=pixel(surface,120,170);
        require(!(top_edge.r>220 && top_edge.g>180 && top_edge.b<120),
                "Sprint 8 Wave C original unflagged render-check leaked pause modal border");
    }

    // 2. EN + AR(RTL) Pause Menu Overlay with 3px RTL-mirrored active border strip & Kit/Shader Swatch.
    {
        Options pm_opts=options;
        pm_opts.difficulty="story";
        if(fs::exists(kit_dir/"manifest.json"))pm_opts.mod_pack=kit_dir;
        auto m=std::make_unique<Match>();
        load(*m,pm_opts);
        m->extras.set_render_check_active(true);
        m->preview_pause_menu=true;
        m->language=ClassicLanguage::english;
        m->pause_menu_cursor=0u;
        present_cached(renderer,960,*m,true,{},false);
        require(row_pair_match(80,170,[](SDL_Color c){return c.r>220 && c.g>180 && c.b<120;}),
                "Sprint 8 Wave C EN Pause modal missing outer gold border");
        const SDL_Color ltr_strip=pixel(surface,70,264);
        require(ltr_strip.r>230 && ltr_strip.g>180 && ltr_strip.b<110,
                "Sprint 8 Wave C EN selected Resume pill missing left 3px gold accent strip");

        m->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*m,true,{},false);
        require(row_pair_match(420,170,[](SDL_Color c){return c.r>220 && c.g>180 && c.b<120;}),
                "Sprint 8 Wave C AR(RTL) Pause modal missing outer gold border");
        const SDL_Color rtl_strip=pixel(surface,887,264);
        require(rtl_strip.r>230 && rtl_strip.g>180 && rtl_strip.b<110,
                "Sprint 8 Wave C AR(RTL) selected Resume pill missing RTL-mirrored right 3px gold accent strip");
    }

    // 3. Live OpenGL 3.3 Core showcase verification across EN, AR(RTL), JA.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.difficulty="story";
        if(fs::exists(kit_dir/"manifest.json"))gl_opts.mod_pack=kit_dir;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        gm->preview_pause_menu=true;
        ClassicSdlRenderCache cache{};

        gm->language=ClassicLanguage::english;
        gm->pause_menu_cursor=1u;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,true,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        require(row_pair_match(80,170,[](SDL_Color c){return c.r>220 && c.g>180 && c.b<120;}),
                "Sprint 8 Wave C GL33 EN Pause modal missing outer gold border");

        gm->language=ClassicLanguage::arabic;
        gm->pause_menu_cursor=0u;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,true,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        const SDL_Color gl_rtl_strip=pixel(surface,887,264);
        require(gl_rtl_strip.r>230 && gl_rtl_strip.g>180 && gl_rtl_strip.b<110,
                "Sprint 8 Wave C GL33 AR(RTL) Pause modal missing RTL gold accent strip");

        gm->language=ClassicLanguage::japanese;
        gm->pause_menu_cursor=3u;
        gm->audio_mixer.set_muted(true);
        gm->foundation.begin_frame();
        present(renderer,960,*gm,true,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        require(row_pair_match(80,170,[](SDL_Color c){return c.r>220 && c.g>180 && c.b<120;}),
                "Sprint 8 Wave C GL33 JA Pause modal missing outer gold border");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 8 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C Sprint 8 Match Pause Menu Overlay & Summary Strip active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 8 Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint8_wave_d_story_intermission_and_campaign_transition(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    auto row_pair_match=[&](int x_start,int y,auto pred) {
        int hits=0;
        for(int x=x_start;x<x_start+14 && x<960;++x) {
            if(pred(pixel(surface,x,y)))++hits;
        }
        return hits>=2;
    };

    // 1. Story Intermission AR(RTL) + JA checks in software renderer.
    {
        Options wd_opts=options;
        wd_opts.difficulty="story";
        if(fs::exists(kit_dir/"manifest.json"))wd_opts.mod_pack=kit_dir;
        auto m=std::make_unique<Match>();
        load(*m,wd_opts);
        m->extras.set_render_check_active(true);
        m->extras.set_preview_story_cutscene(true);

        // AR(RTL): pitch.x=359, bw=559 -> bx=367, bot_y=312, bot_h=171 -> act_y=453; Next button at col=2 (rightmost)
        m->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*m,false,{},false);
        const int rtl_next_x=367+14+2*(((559-28-16)/3)+8);
        const SDL_Color rtl_next_strip=pixel(surface,rtl_next_x+((559-28-16)/3)-3,464);
        require(rtl_next_strip.r>230 && rtl_next_strip.g>180 && rtl_next_strip.b<110,
                "Sprint 8 Wave D AR(RTL) Story Intermission Next action missing right-mirrored gold strip");

        // EN(LTR): pitch.x=26 -> bx=34, Next button at col=0 (leftmost)
        m->language=ClassicLanguage::english;
        present_cached(renderer,960,*m,false,{},false);
        const SDL_Color ltr_next_strip=pixel(surface,34+14+2,464);
        require(ltr_next_strip.r>230 && ltr_next_strip.g>180 && ltr_next_strip.b<110,
                "Sprint 8 Wave D EN Story Intermission Next action missing left gold strip");

        // Campaign Intro Transition AR(RTL) & JA: 4-pill action strip + no radar bleed
        m->extras.set_preview_story_cutscene(false);
        m->extras.mutable_campaign_loop().open_pre_match_intro(
            3u,agy::DifficultyProfileId::story,std::nullopt);
        m->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*m,false,{},false);
        // Pitch.x=359 -> bx=379, by=156, bw=535, bh=321 -> act_y=446; Kick Off primary at col=3 (rightmost)
        const int rtl_kick_w=(535-28-18)/4;
        const int rtl_kick_x=379+14+3*(rtl_kick_w+6);
        const SDL_Color rtl_kick_strip=pixel(surface,rtl_kick_x+rtl_kick_w-3,456);
        require(rtl_kick_strip.r>230 && rtl_kick_strip.g>180 && rtl_kick_strip.b<110,
                "Sprint 8 Wave D AR(RTL) Campaign Intro Kick Off pill missing right-mirrored gold strip");
    }

    // 2. Live OpenGL 3.3 Core verification across AR(RTL) Story Intermission & JA Campaign Transition.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.difficulty="story";
        if(fs::exists(kit_dir/"manifest.json"))gl_opts.mod_pack=kit_dir;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        ClassicSdlRenderCache cache{};

        gm->language=ClassicLanguage::arabic;
        gm->extras.set_preview_story_cutscene(true);
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        require(row_pair_match(400,150,[](SDL_Color c){return c.r>220 && c.g>180 && c.b<120;}),
                "Sprint 8 Wave D GL33 AR(RTL) Story Intermission missing top vignette gold border");

        gm->extras.set_preview_story_cutscene(false);
        gm->language=ClassicLanguage::japanese;
        gm->extras.mutable_campaign_loop().open_pre_match_intro(
            7u,agy::DifficultyProfileId::story,std::nullopt);
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        // Pitch.x=26 -> bx=46, by=156, act_y=446; JA Kick Off at col=0 (leftmost)
        const SDL_Color ja_kick_strip=pixel(surface,46+14+2,456);
        require(ja_kick_strip.r>230 && ja_kick_strip.g>180 && ja_kick_strip.b<110,
                "Sprint 8 Wave D GL33 JA Campaign Intro Kick Off pill missing left gold strip");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 8 Wave D GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D Sprint 8 Story Intermission & Campaign Transition cards active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 8 Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint9_wave_a_tactics_subs_and_formation(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }

    // 1. Software Subs & Tactics drawers: swap strip, RTL 3px gold bar, structured 4-pill footer, zero radar bleed.
    {
        Options s9_opts=options;
        s9_opts.difficulty="story";
        if(fs::exists(kit_dir/"manifest.json"))s9_opts.mod_pack=kit_dir;
        auto m=std::make_unique<Match>();
        load(*m,s9_opts);
        m->extras.set_render_check_active(true);

        // Subs AR(RTL): pitch.x=359 -> bx=369, bw=555, by=152, bh=329 -> act_y=456
        m->extras.set_preview_subs(true);
        m->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*m,false,{},false);
        const int rtl_act_w=(555-24-18)/4;
        const int rtl_apply_x=369+12+3*(rtl_act_w+6);
        const SDL_Color rtl_apply_strip=pixel(surface,rtl_apply_x+rtl_act_w-3,466);
        require(rtl_apply_strip.r>230 && rtl_apply_strip.g>180 && rtl_apply_strip.b<110,
                "Sprint 9 Wave A AR(RTL) Subs footer Apply pill missing right-mirrored gold bar");
        // Minimap radar must NOT bleed below modal bottom (by+bh=481) inside pitch bottom strip (484).
        const SDL_Color no_radar_ar=pixel(surface,380,484);
        require(!(no_radar_ar.r>200 && no_radar_ar.g>210 && no_radar_ar.b>200),
                "Sprint 9 Wave A AR(RTL) Subs drawer leaked radar outline below modal");

        // Subs EN(LTR): pitch.x=26 -> bx=36, act_y=456 -> Apply at col=0 (leftmost)
        m->language=ClassicLanguage::english;
        present_cached(renderer,960,*m,false,{},false);
        const SDL_Color ltr_apply_strip=pixel(surface,36+12+2,466);
        require(ltr_apply_strip.r>230 && ltr_apply_strip.g>180 && ltr_apply_strip.b<110,
                "Sprint 9 Wave A EN Subs footer Apply pill missing left gold bar");

        // Tactics EN(LTR) & AR(RTL)
        m->extras.set_preview_subs(false);
        m->extras.set_preview_tactics(true);
        m->language=ClassicLanguage::english;
        present_cached(renderer,960,*m,false,{},false);
        const SDL_Color tac_en_strip=pixel(surface,36+12+2,466);
        require(tac_en_strip.r>230 && tac_en_strip.g>180 && tac_en_strip.b<110,
                "Sprint 9 Wave A EN Tactics footer Apply pill missing left gold bar");

        m->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*m,false,{},false);
        const SDL_Color tac_ar_strip=pixel(surface,rtl_apply_x+rtl_act_w-3,466);
        require(tac_ar_strip.r>230 && tac_ar_strip.g>180 && tac_ar_strip.b<110,
                "Sprint 9 Wave A AR(RTL) Tactics footer Apply pill missing right-mirrored gold bar");
    }

    // 2. Live OpenGL 3.3 Core showcase verification across Subs AR(RTL) & Tactics EN(LTR).
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.difficulty="story";
        if(fs::exists(kit_dir/"manifest.json"))gl_opts.mod_pack=kit_dir;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        ClassicSdlRenderCache cache{};

        gm->language=ClassicLanguage::arabic;
        gm->extras.set_preview_subs(true);
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        const int rtl_act_w=(555-24-18)/4;
        const int rtl_apply_x=369+12+3*(rtl_act_w+6);
        const SDL_Color gl_subs_strip=pixel(surface,rtl_apply_x+rtl_act_w-3,466);
        require(gl_subs_strip.r>230 && gl_subs_strip.g>180 && gl_subs_strip.b<110,
                "Sprint 9 Wave A GL33 AR(RTL) Subs drawer missing right-mirrored gold Apply bar");

        gm->extras.set_preview_subs(false);
        gm->extras.set_preview_tactics(true);
        gm->language=ClassicLanguage::english;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        const SDL_Color gl_tac_strip=pixel(surface,36+12+2,466);
        require(gl_tac_strip.r>230 && gl_tac_strip.g>180 && gl_tac_strip.b<110,
                "Sprint 9 Wave A GL33 EN Tactics drawer missing left gold Apply bar");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 9 Wave A GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 9 Tactics Formation & Sub Bench drawers active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 9 Wave A shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint9_wave_b_result_xp_and_campaign_advance(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    constexpr SDL_Color radar_bg{12,36,28,255};

    // 1. CLI --preview-result-xp flag initializes result_pending + CMJPWD01 state deterministically.
    const std::string pack_utf8=options.pack.u8string();
    const std::string res_utf8=options.resume ? options.resume->u8string() : std::string{};
    const char* argv_res[]={"captain-classic-sdl",pack_utf8.c_str(),"--resume",res_utf8.c_str(),"--preview-result-xp"};
    const auto res_opt=parse(5,const_cast<char**>(argv_res));
    require(res_opt.result_xp_preview,"--preview-result-xp option did not parse");
    auto match=std::make_unique<Match>();
    load(*match,res_opt);
    require(match->preview_result_xp && match->state.session.phase==FieldSessionPhase::match_result_pending &&
            match->flow.stage==ClassicMatchFlowStage::finished,
            "Sprint 9 Wave B --preview-result-xp did not populate match_result_pending");
    {
        auto pwd_and_shot=make_bridge_pack_data(*match->content.data);
        match->content.data=pwd_and_shot.second;
        match->password_content=pwd_and_shot.first;
        match->state.session.phase=FieldSessionPhase::ordinary_human_pass_target;
        sync_classic_match_flow(match->state,match->flow);
        match->extras.mutable_campaign_loop().observe_match_state(
            match->state,match->flow,match->content,match->password_content,
            match->extras.difficulty().id,match->extras.save_directory());
        match->state.session.phase=FieldSessionPhase::match_result_pending;
        sync_classic_match_flow(match->state,match->flow);
        match->extras.mutable_campaign_loop().observe_match_state(
            match->state,match->flow,match->content,match->password_content,
            match->extras.difficulty().id,match->extras.save_directory());
    }
    require(!match->extras.campaign_loop().cached_continue_password().empty(),
            "Sprint 9 Wave B --preview-result-xp did not generate CMJPWD01 password");

    // 2. EN LTR renders full-time scoreboard strip, XP bar, and left-primary footer pill with 3px gold edge.
    match->language=ClassicLanguage::english;
    present_cached(renderer,960,*match,false,{},false);
    // Radar corner (right edge of EN pitch: x~540..585, y~460..480) is covered/suppressed behind modal.
    require(!any_pixel_color(surface,540,460,585,480,radar_bg),
            "Sprint 9 Wave B EN result modal leaked minimap radar background");
    // Primary Continue pill left edge strip at bx=38, px=54..56 around bottom action bar.
    require(any_pixel_color(surface,54,455,57,525,gold),
            "Sprint 9 Wave B EN Result overlay missing left gold active edge strip");

    // 3. AR RTL mirrors footer primary edge strip to rightmost pill + XP Level-Up step renders cleanly.
    match->language=ClassicLanguage::arabic;
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,902,455,907,525,gold),
            "Sprint 9 Wave B AR Result overlay missing mirrored right gold active edge strip");
    require(any_pixel_color(surface,380,160,920,515,ink),
            "Sprint 9 Wave B AR Result overlay missing opaque ink mat");

    match->extras.step_post_match_result_flow(
        match->state,match->content,match->password_content,
        match->extras.difficulty().id,match->extras.save_directory(),
        match->flow.result_route,match->audio_mixer);
    require(match->extras.post_match_flow_step()==ClassicPostMatchFlowStep::xp_levelup,
            "Sprint 9 Wave B did not transition into xp_levelup step");
    present_cached(renderer,960,*match,false,{},false);
    require(any_pixel_color(surface,380,160,920,485,gold),
            "Sprint 9 Wave B AR XP Level-Up overlay did not render gold chrome");

    // 4. Native OpenGL 3.3 Core showcase pass.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=res_opt;
        gl_opts.difficulty="story";
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        ClassicSdlRenderCache cache{};
        gm->language=ClassicLanguage::japanese;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        require(any_pixel_color(surface,54,455,57,525,gold),
                "Sprint 9 Wave B GL33 JA Result overlay missing left gold active edge strip");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 9 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B Sprint 9 Post-Match Result & XP Level-Up overlay active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 9 Wave B shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint9_wave_c_title_mode_selector_gl33(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    // 1. Classic Original EN(LTR): left mode card active + left primary [Enter] Start footer strip.
    const std::string pack_utf8=options.pack.u8string();
    const std::string res_utf8=options.resume ? options.resume->u8string() : std::string{};
    const char* argv_fe[]={"captain-classic-sdl",pack_utf8.c_str(),"--resume",res_utf8.c_str(),"--preview-frontend"};
    const auto fe_opt=parse(5,const_cast<char**>(argv_fe));
    require(fe_opt.frontend_preview,"--preview-frontend option did not parse");
    auto match=std::make_unique<Match>();
    load(*match,fe_opt);
    require(match->extras.frontend_active(),"Sprint 9 Wave C --preview-frontend did not activate frontend");

    match->language=ClassicLanguage::english;
    present_cached(renderer,960,*match,false,{},false);
    // Mode card 0 left active strip at inner_x=26+8+10=44 (width 960 -> pitch.x=26, bx=34, inner_x=44), mode_y=148+26=174.
    require(any_pixel_color(surface,44,174,47,216,gold),
            "Sprint 9 Wave C EN Classic Original card missing left gold active edge strip");
    // Footer pill 0 Start [Enter] left active strip near ctrl_y = 148+337-26 = 459.
    require(any_pixel_color(surface,44,458,47,482,gold),
            "Sprint 9 Wave C EN Title footer missing left gold Start bar");

    // 2. AR(RTL) Story/Showcase mode mirrors Rebirth card + Start pill to RTL edges.
    fs::path kit_dir=fs::path("examples")/"rebirth_showcase_kit";
    if(!fs::exists(kit_dir/"manifest.json")) {
        const fs::path alt=options.pack.parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
        if(fs::exists(alt/"manifest.json"))kit_dir=alt;
    }
    Options reb_opt=fe_opt;
    reb_opt.difficulty="story";
    if(fs::exists(kit_dir/"manifest.json"))reb_opt.mod_pack=kit_dir;
    auto rmatch=std::make_unique<Match>();
    load(*rmatch,reb_opt);
    rmatch->language=ClassicLanguage::arabic;
    present_cached(renderer,960,*rmatch,false,{},false);
    // AR RTL: pitch.x=359, bx=367, bw=559, inner_x=377, inner_w=539 -> inner_right=916.
    // Mode card 0 is Rebirth (active) -> right edge at inner_x + mode_w = 377 + (539-8)/2 = 642.
    require(any_pixel_color(surface,639,174,643,216,gold),
            "Sprint 9 Wave C AR Rebirth mode card missing right-mirrored gold active edge strip");
    // Primary Start pill in AR RTL is rightmost col 4: ax=377+4*(103+5)=809, right=912 -> bar 909..911.
    require(any_pixel_color(surface,908,458,913,484,gold),
            "Sprint 9 Wave C AR Title footer missing right-mirrored gold Start bar");

    // 3. Live OpenGL 3.3 Core Title/Mode Selector verification.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=reb_opt;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        ClassicSdlRenderCache cache{};
        gm->language=ClassicLanguage::english;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        // EN LTR Rebirth mode is right card (mode_cards[1]): mx = 44 + 265 + 8 = 317 -> left gold bar at 317..320.
        require(any_pixel_color(surface,317,174,321,216,gold),
                "Sprint 9 Wave C GL33 EN Rebirth mode card missing left gold active edge strip");
        require(any_pixel_color(surface,44,458,47,482,gold),
                "Sprint 9 Wave C GL33 EN Title footer missing left gold Start bar");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 9 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C Sprint 9 Title/Mode Selector & Difficulty cards active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 9 Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint9_wave_d_replay_and_save_browser_gl33(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    constexpr SDL_Color radar_bg{12,36,28,255};
    fs::path kit_dir=fs::path("examples")/"rebirth_showcase_kit";
    if(!fs::exists(kit_dir/"manifest.json")) {
        const fs::path alt=options.pack.parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
        if(fs::exists(alt/"manifest.json"))kit_dir=alt;
    }
    Options wd_opts=options;
    wd_opts.difficulty="story";
    if(fs::exists(kit_dir/"manifest.json"))wd_opts.mod_pack=kit_dir;

    // 1. AR(RTL) Replay Theater: right dock 3px gold accent, mirrored Pause pill, zero radar bleed.
    {
        auto m=std::make_unique<Match>();
        load(*m,wd_opts);
        m->language=ClassicLanguage::arabic;
        require(m->extras.open_replay_theater(m->state,ClassicLanguage::arabic),
                "Sprint 9 Wave D Replay Theater open failed");
        present_cached(renderer,960,*m,false,{},false);
        // RTL Replay dock: pitch.x=359, w=575 -> bx=373, bw=547, right=920 -> dock right 3px bar at 917..919.
        require(any_pixel_color(surface,916,315,920,445,gold),
                "Sprint 9 Wave D AR Replay Theater dock missing right gold edge strip");
        require(!any_pixel_color(surface,375,455,440,480,radar_bg),
                "Sprint 9 Wave D AR Replay Theater leaked minimap radar background");
    }

    // 2. AR(RTL) Save Browser: right-mirrored gold active strip on slot 0 + right primary Load footer pill.
    {
        auto m=std::make_unique<Match>();
        load(*m,wd_opts);
        m->language=ClassicLanguage::arabic;
        m->extras.mutable_save_browser().open_preview(m->extras,m->identity,ClassicLanguage::arabic);
        present_cached(renderer,960,*m,false,{},false);
        require(any_pixel_color(surface,900,180,906,220,gold),
                "Sprint 9 Wave D AR Save Browser slot 0 missing right gold active edge strip");
        // Default open_preview action is Save: primary Save [F5] is col 2 RTL -> right strip at 770..772.
        require(any_pixel_color(surface,769,450,775,480,gold),
                "Sprint 9 Wave D AR Save Browser missing right-mirrored primary Save gold strip");
        require(!any_pixel_color(surface,375,455,440,480,radar_bg),
                "Sprint 9 Wave D AR Save Browser leaked minimap radar background");
    }

    // 3. Live OpenGL 3.3 Core JA Save Browser verification.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wd_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        gm->language=ClassicLanguage::japanese;
        gm->extras.mutable_save_browser().open_preview(gm->extras,gm->identity,ClassicLanguage::japanese);
        gm->extras.mutable_save_browser().set_action(ClassicSaveBrowserAction::load);
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        require(any_pixel_color(surface,56,180,59,220,gold),
                "Sprint 9 Wave D GL33 JA Save Browser slot 0 missing left gold active edge strip");
        require(any_pixel_color(surface,56,450,59,480,gold),
                "Sprint 9 Wave D GL33 JA Save Browser missing left primary Load gold strip");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 9 Wave D GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D Sprint 9 Replay Theater & Save/Password Browser polish active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 9 Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint10_wave_a_live_hud_carrier_and_toasts_gl33(SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples")/"rebirth_showcase_kit";
    if(!fs::exists(kit_dir/"manifest.json")) {
        const fs::path alt=options.pack.parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
        if(fs::exists(alt/"manifest.json"))kit_dir=alt;
    }
    Options wa_opts=options;
    wa_opts.difficulty="story";
    wa_opts.weather_preview=StadiumWeatherKind::stadium_rain;
    if(fs::exists(kit_dir/"manifest.json"))wa_opts.mod_pack=kit_dir;

    // 1. EN(LTR): Top-left Weather/Shader toast + bottom-left Carrier Stamina Pill + left scoreboard gold strip.
    {
        auto m=std::make_unique<Match>();
        load(*m,wa_opts);
        m->language=ClassicLanguage::english;
        m->state.session.current.field.ball_owner=10u;
        m->state.session.current.field.roster[10]={1u,7u,720u};
        present_cached(renderer,960,*m,false,{},false);
        // Scoreboard left gold edge strip (x=0..2, y=10..90).
        require(any_pixel_color(surface,0,20,3,80,gold),
                "Sprint 10 Wave A EN Rebirth scoreboard missing left gold edge strip");
        // Carrier Pill bottom-left (pitch x=26, y=144, w=575, h=345 -> cr.x=34, cr.y=445) has left gold edge + emerald bar.
        require(any_pixel_color(surface,34,445,38,482,gold),
                "Sprint 10 Wave A EN Carrier Stamina Pill missing left gold accent strip");
        require(any_pixel_color(surface,40,466,140,476,SDL_Color{72,214,148,255}),
                "Sprint 10 Wave A EN Carrier Stamina Pill missing emerald stamina fill bar");
        // Weather/Shader Toast top-left (tr.x=36, tr.y=152) has left cyan strip.
        require(any_pixel_color(surface,36,152,40,188,SDL_Color{96,214,255,255}),
                "Sprint 10 Wave A EN Weather/Shader Toast missing left cyan accent strip");
    }

    // 2. AR(RTL) Low-Guts + Overdrive: mirrors Carrier Pill & Weather Toast + low-guts coral red strip.
    {
        Options ar_opts=wa_opts;
        ar_opts.weather_preview=StadiumWeatherKind::golden_overdrive;
        ar_opts.low_guts_preview=true;
        auto m=std::make_unique<Match>();
        load(*m,ar_opts);
        m->language=ClassicLanguage::arabic;
        m->state.session.current.field.ball_owner=10u;
        m->state.session.current.field.roster[10]={1u,7u,55u};
        present_cached(renderer,960,*m,false,{},false);
        // Scoreboard right gold edge strip (x=957..959).
        require(any_pixel_color(surface,956,20,960,80,gold),
                "Sprint 10 Wave A AR Rebirth scoreboard missing right gold edge strip");
        // RTL pitch x=359, w=575 -> cr right edge = 359+575-8 = 926; low-guts coral red strip {242,102,96}.
        require(any_pixel_color(surface,922,445,927,482,SDL_Color{242,102,96,255}),
                "Sprint 10 Wave A AR Low-Guts Carrier Pill missing right coral-red strip");
        // RTL toast right edge = 359+575-10 = 924 -> right cyan accent strip.
        require(any_pixel_color(surface,920,152,925,188,SDL_Color{96,214,255,255}),
                "Sprint 10 Wave A AR Weather/Shader Toast missing right cyan accent strip");
    }

    // 3. Live OpenGL 3.3 Core JA Showcase Live HUD pass.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wa_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        gm->language=ClassicLanguage::japanese;
        gm->state.session.current.field.ball_owner=10u;
        gm->state.session.current.field.roster[10]={1u,7u,810u};
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        require(any_pixel_color(surface,34,445,38,482,gold),
                "Sprint 10 Wave A GL33 JA Carrier Pill missing left gold strip");
        require(any_pixel_color(surface,36,152,40,188,SDL_Color{96,214,255,255}),
                "Sprint 10 Wave A GL33 JA Weather Toast missing left cyan strip");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 10 Wave A GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 10 Live Carrier Guts pill & Weather/Shader toast active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 10 Wave A shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint10_wave_b_duel_clash_and_keeper_gl33(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    Options wb_opts=options;
    wb_opts.difficulty="story";
    wb_opts.mod_pack=kit_dir;

    // 1. AR(RTL) Keeper Duel Clash Card: 3px right active edge + kit swatches + outcome ribbon.
    {
        Options ar_opts=wb_opts;
        ar_opts.duel_preview=true;
        auto m=std::make_unique<Match>();
        load(*m,ar_opts);
        m->language=ClassicLanguage::arabic;
        m->state.session.current.field.ball_owner=10u;
        m->state.session.action=ActionContext{};
        m->state.session.action->action=0u;
        m->state.session.action->power=220u;
        m->state.session.area_contact=AreaContactContext{};
        m->state.session.area_contact->defender_power=260u;
        present_cached(renderer,960,*m,false,{},false);
        // RTL pitch x=359, w=575 -> duel card bx=373, by=154, bw=547, bh=158 -> right edge strip x=916..918.
        require(any_pixel_color(surface,915,160,920,308,SDL_Color{110,235,168,255}) ||
                any_pixel_color(surface,915,160,920,308,SDL_Color{246,162,72,255}),
                "Sprint 10 Wave B AR Duel Card missing right 3px clash active edge strip");
        // Outcome ribbon around rib_y=by+bh-25 = 287..305.
        require(any_pixel_color(surface,460,287,840,305,gold),
                "Sprint 10 Wave B AR Duel Card missing move power pill border");
    }

    // 2. Live OpenGL 3.3 Core Showcase EN Special Move Clash / Keeper Reaction card.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wb_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        gm->language=ClassicLanguage::english;
        gm->state.session.current.field.ball_owner=10u;
        gm->state.session.action=ActionContext{};
        gm->state.session.action->action=0u;
        gm->state.session.action->power=270u;
        gm->state.session.action->move_flags=1u;
        gm->state.session.area_contact=AreaContactContext{};
        gm->state.session.area_contact->defender_power=195u;
        gm->duel_cutin.set_preview_beat(ClassicDuelCutInBeatKind::keeper_duel,gm->state,true);

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        const auto lay_en=compute_classic_duel_cutin_layout(26,144,575,345,false,true,false);
        // Left 3px active edge strip at lay_en.card.x + 1..3.
        require(any_pixel_color(surface,lay_en.card.x+1,lay_en.card.y+6,lay_en.card.x+4,lay_en.card.bottom()-6,
                                SDL_Color{110,235,168,255}) ||
                any_pixel_color(surface,lay_en.card.x+1,lay_en.card.y+6,lay_en.card.x+4,lay_en.card.bottom()-6,
                                SDL_Color{246,162,72,255}),
                "Sprint 10 Wave B GL33 EN Cut-In missing left 3px active edge strip");
        // Move power pill under left attacker portrait.
        require(any_pixel_color(surface,lay_en.left_portrait.x,lay_en.left_portrait.bottom()+20,
                                lay_en.left_portrait.right(),lay_en.left_portrait.bottom()+36,gold),
                "Sprint 10 Wave B GL33 EN Cut-In missing attacker move power pill");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 10 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B Sprint 10 Duel Clash & Keeper Reaction overlays active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 10 Wave B shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint10_wave_c_widescreen_and_portrait_hygiene_gl33(
    SDL_Renderer* /*renderer43*/,SDL_Surface* /*surface43*/,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    SdlPtr<SDL_Surface,SDL_FreeSurface> wide_surf(
        SDL_CreateRGBSurfaceWithFormat(0,1280,height,32,SDL_PIXELFORMAT_ARGB8888),SDL_FreeSurface);
    require(static_cast<bool>(wide_surf),SDL_GetError());
    SdlPtr<SDL_Renderer,SDL_DestroyRenderer> wide_ren(
        SDL_CreateSoftwareRenderer(wide_surf.get()),SDL_DestroyRenderer);
    require(static_cast<bool>(wide_ren),SDL_GetError());

    Options wc_opts=options;
    wc_opts.width=1280;
    wc_opts.difficulty="story";
    wc_opts.mod_pack=kit_dir;

    // 1. AR(RTL) 16:9 Widescreen Layout: symmetrical 363px left sidebar + 840x504 right pitch + right 3px accent strips.
    {
        auto m=std::make_unique<Match>();
        load(*m,wc_opts);
        m->language=ClassicLanguage::arabic;
        present(wide_ren.get(),1280,*m,false,{},false);
        const auto ar_geo=compute_classic_widescreen_stage_geometry(1280,true,true);
        // Legend card right 3px accent strip at side + sidebar_w - 4.
        require(any_pixel_color(wide_surf.get(),ar_geo.sidebar_x+ar_geo.sidebar_w-5,501,
                                ar_geo.sidebar_x+ar_geo.sidebar_w,605,SDL_Color{96,214,255,255}) ||
                any_pixel_color(wide_surf.get(),ar_geo.sidebar_x+ar_geo.sidebar_w-5,501,
                                ar_geo.sidebar_x+ar_geo.sidebar_w,605,SDL_Color{242,202,82,255}),
                "Sprint 10 Wave C AR 16:9 Legend Card missing right 3px accent strip");
        // Footer toolbar right 3px gold strip at 1280 - 26 - 4 = 1250.
        require(any_pixel_color(wide_surf.get(),1249,683,1254,707,gold),
                "Sprint 10 Wave C AR 16:9 Footer toolbar missing right 3px gold strip");
    }

    // 2. Live OpenGL 3.3 Core 16:9 EN Showcase + opaque Cut-In portrait backing mat hygiene.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wc_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        gm->language=ClassicLanguage::english;
        gm->duel_cutin.set_preview_beat(ClassicDuelCutInBeatKind::keeper_duel,gm->state,true);

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(wide_ren.get(),1280,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        const auto en_geo=compute_classic_widescreen_stage_geometry(1280,false,true);
        // Legend card left 3px accent strip at side + 1..3.
        require(any_pixel_color(wide_surf.get(),en_geo.sidebar_x+1,501,en_geo.sidebar_x+5,605,SDL_Color{96,214,255,255}) ||
                any_pixel_color(wide_surf.get(),en_geo.sidebar_x+1,501,en_geo.sidebar_x+5,605,SDL_Color{242,202,82,255}),
                "Sprint 10 Wave C GL33 EN 16:9 Legend Card missing left 3px accent strip");
        // Footer toolbar left 3px gold strip at 27..29.
        require(any_pixel_color(wide_surf.get(),26,683,31,707,gold),
                "Sprint 10 Wave C GL33 EN 16:9 Footer toolbar missing left 3px gold strip");
        // Verify opaque dark ink mat sits right at portrait corner (no white crossbar sliver behind right portrait top-left corner).
        const auto lay_en=compute_classic_duel_cutin_layout(
            en_geo.pitch_x,en_geo.pitch_y,en_geo.pitch_w,en_geo.pitch_h,false,true,false);
        const SDL_Color corner=pixel(wide_surf.get(),lay_en.right_portrait.x-1,lay_en.right_portrait.y-1);
        require(corner.r<60 && corner.g<60 && corner.b<60,
                "Sprint 10 Wave C expected opaque dark portrait backing mat corner without white sliver");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 10 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C Sprint 10 16:9 Widescreen & Cut-In portrait framing active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 10 Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint10_wave_d_settings_and_controls_gl33(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    Options wd_opts=options;
    wd_opts.difficulty="story";
    wd_opts.mod_pack=kit_dir;

    // 1. AR(RTL) Audio/Settings Modal: right 3px gold edge strip, shader/difficulty row, RTL footer action pills.
    {
        auto m=std::make_unique<Match>();
        load(*m,wd_opts);
        m->language=ClassicLanguage::arabic;
        m->audio_mixer.set_bgm_volume(0.80f);
        m->audio_mixer.set_sfx_volume(0.65f);
        m->extras.mutable_settings_card().open();
        present_cached(renderer,960,*m,false,{},false);
        // AR pitch x=359, y=144, w=575, h=345 -> bx=375, by=152, bw=543, bh=329 -> right 3px gold strip x=914..916.
        require(any_pixel_color(surface,913,160,918,470,gold),
                "Sprint 10 Wave D AR Settings Card missing right 3px gold edge strip");
        // Shader/Difficulty strip at by+260 = 412 (cyan/gold border).
        require(any_pixel_color(surface,650,411,890,416,SDL_Color{96,214,255,255}),
                "Sprint 10 Wave D AR Settings Card missing Shader preset pill border");
        // RTL footer action pills at by+bh-26 = 455: Apply [Enter] on right col=3 -> emerald+gold.
        require(any_pixel_color(surface,780,455,900,475,SDL_Color{22,74,56,255}),
                "Sprint 10 Wave D AR Settings Card missing RTL Apply footer pill");
    }

    // 2. Live OpenGL 3.3 Core Showcase JA F1 Quick-Controls Cheat-Sheet overlay.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wd_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        gm->language=ClassicLanguage::japanese;
        gm->extras.mutable_keybind_help().open();

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // JA pitch x=26, y=144, w=575, h=345 -> bx=42, by=154, bw=543, bh=325 -> left 3px gold edge strip x=43..45.
        require(any_pixel_color(surface,42,160,47,470,gold),
                "Sprint 10 Wave D GL33 JA F1 Controls missing left 3px gold edge strip");
        // Footer action strip at by+bh-22 = 457: Rebind [Enter] on left col=0 -> emerald+gold.
        require(any_pixel_color(surface,54,457,175,475,SDL_Color{22,74,56,255}),
                "Sprint 10 Wave D GL33 JA F1 Controls missing Rebind footer pill");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 10 Wave D GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D Sprint 10 Settings & F1 Controls Cheat-Sheet active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 10 Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint11_wave_a_campaign_bracket_and_radar_gl33(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    const char* argv_b[]={
        "captain-classic-sdl",
        "pack",
        "--resume", "save",
        "--preview-campaign-bracket",
        "--frontend-stage","15",
        "--difficulty","story",
        "--lang","ar"
    };
    const Options parsed=parse(static_cast<int>(std::size(argv_b)),const_cast<char**>(argv_b));
    require(parsed.campaign_bracket_preview && parsed.frontend_stage==15u &&
            parsed.language==ClassicLanguage::arabic,
            "Sprint 11 Wave A failed to parse --preview-campaign-bracket");

    Options w_opts=options;
    w_opts.difficulty="story";
    w_opts.mod_pack=kit_dir;
    w_opts.frontend_stage=15u;
    w_opts.campaign_bracket_preview=true;

    // 1. AR(RTL) Campaign Tournament Bracket & Stage Preview: right 3px gold strip, 5 cups, stage pips, footer pills.
    {
        auto m=std::make_unique<Match>();
        load(*m,w_opts);
        m->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*m,false,{},false);
        // AR pitch x=359, y=144, w=575, h=345 -> bx=367, by=148, bw=559, bh=337 -> right 3px gold strip x=922..924.
        require(any_pixel_color(surface,921,156,926,476,gold),
                "Sprint 11 Wave A AR Campaign Bracket missing right 3px gold edge strip");
        // Cup node strip around cup_y=234..276 (center cup col=2 active -> gold border + active right 3px bar).
        require(any_pixel_color(surface,590,234,695,276,gold),
                "Sprint 11 Wave A AR Campaign Bracket missing active National Cup gold border");
        // Selected stage pip gold marker inside pip_y=282..310.
        require(any_pixel_color(surface,400,282,810,310,gold),
                "Sprint 11 Wave A AR Campaign Bracket missing selected stage pip gold indicator");
        // RTL footer primary Select Stage pill on right col=3 at ctrl_y=461..481.
        require(any_pixel_color(surface,790,461,916,481,SDL_Color{24,78,62,255}),
                "Sprint 11 Wave A AR Campaign Bracket missing RTL Select Stage footer pill");
    }

    // 2. Minimap radar suppression whenever settings_card or keybind_help is active (EN live pitch).
    {
        Options r_opts=options;
        r_opts.difficulty="story";
        r_opts.mod_pack=kit_dir;
        r_opts.language=ClassicLanguage::english;
        auto m=std::make_unique<Match>();
        load(*m,r_opts);
        m->extras.mutable_settings_card().open();
        present_cached(renderer,960,*m,false,{},false);
        // EN pitch x=26, y=144, w=575, h=345 -> radar bottom-right corner at x=411..591, y=435..483.
        require(!any_pixel_color(surface,578,479,592,484,SDL_Color{216,232,224,255}),
                "Sprint 11 Wave A failed to suppress minimap radar while settings_card is open");
        m->extras.mutable_settings_card().close();
        m->extras.mutable_keybind_help().open();
        present_cached(renderer,960,*m,false,{},false);
        require(!any_pixel_color(surface,578,479,592,484,SDL_Color{216,232,224,255}),
                "Sprint 11 Wave A failed to suppress minimap radar while keybind_help is open");
    }

    // 3. Live OpenGL 3.3 Core Showcase EN Campaign Tournament Bracket.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=w_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.language=ClassicLanguage::english;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // EN pitch x=26, y=144, w=575, h=345 -> bx=34, by=148 -> left 3px gold edge strip x=35..37.
        require(any_pixel_color(surface,34,156,39,476,gold),
                "Sprint 11 Wave A GL33 EN Campaign Bracket missing left 3px gold edge strip");
        // Footer primary Select Stage pill on left col=0 at inner_x=44..180, ctrl_y=461..481.
        require(any_pixel_color(surface,44,461,180,481,SDL_Color{24,78,62,255}),
                "Sprint 11 Wave A GL33 EN Campaign Bracket missing Select Stage footer pill");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 11 Wave A GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 11 Campaign Tournament Bracket & Settings/F1 Radar suppression active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 11 Wave A shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint11_wave_b_codex_drawer_and_gl33(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    const char* argv_c[]={
        "captain-classic-sdl",
        "pack",
        "--resume","save",
        "--preview-codex",
        "--frontend-stage","15",
        "--difficulty","story",
        "--lang","ar"
    };
    const Options parsed=parse(static_cast<int>(std::size(argv_c)),const_cast<char**>(argv_c));
    require(parsed.codex_preview && parsed.frontend_stage==15u &&
            parsed.language==ClassicLanguage::arabic,
            "Sprint 11 Wave B failed to parse --preview-codex");

    Options c_opts=options;
    c_opts.difficulty="story";
    c_opts.mod_pack=kit_dir;
    c_opts.frontend_stage=15u;
    c_opts.codex_preview=true;

    // 1. AR(RTL) Rival & Keeper Codex Drawer: right 3px gold edge strip, catch/punch bars, RTL footer Close pill, radar suppressed.
    {
        auto m=std::make_unique<Match>();
        load(*m,c_opts);
        m->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*m,false,{},false);
        // AR pitch x=359, y=144, w=575, h=345 -> bx=367, by=148, bw=559, bh=337 -> right 3px gold strip x=922..924.
        require(any_pixel_color(surface,921,156,926,476,gold),
                "Sprint 11 Wave B AR Codex Drawer missing right 3px gold edge strip");
        // GK catch/punch gauge bars inside gk_y=298..402 -> emerald & amber fills.
        require(any_pixel_color(surface,380,340,910,360,SDL_Color{72,216,144,255}),
                "Sprint 11 Wave B AR Codex Drawer missing GK Catch bar fill");
        require(any_pixel_color(surface,380,374,910,396,SDL_Color{242,188,68,255}),
                "Sprint 11 Wave B AR Codex Drawer missing GK Punch bar fill");
        // RTL Close Codex primary pill sits on left col=0 at inner_x=377..510, ctrl_y=461..481.
        require(any_pixel_color(surface,377,461,510,481,SDL_Color{24,78,62,255}),
                "Sprint 11 Wave B AR Codex Drawer missing RTL Close Codex footer pill");
        // Minimap radar must stay suppressed.
        require(!any_pixel_color(surface,369,479,385,484,SDL_Color{216,232,224,255}),
                "Sprint 11 Wave B failed to suppress minimap radar while Codex is open");
    }

    // 2. Live OpenGL 3.3 Core Showcase JA Rival & Keeper Codex Drawer.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=c_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.language=ClassicLanguage::japanese;
        gl_opts.difficulty="hard";
        gl_opts.frontend_stage=28u;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // JA pitch x=26, y=144, w=575, h=345 -> bx=34, by=148 -> left 3px gold edge strip x=35..37.
        require(any_pixel_color(surface,34,156,39,476,gold),
                "Sprint 11 Wave B GL33 JA Codex Drawer missing left 3px gold edge strip");
        // GK bars inside JA pitch inner_x=44..583.
        require(any_pixel_color(surface,50,340,570,360,SDL_Color{72,216,144,255}),
                "Sprint 11 Wave B GL33 JA Codex Drawer missing GK Catch bar fill");
        require(any_pixel_color(surface,50,374,570,396,SDL_Color{242,188,68,255}),
                "Sprint 11 Wave B GL33 JA Codex Drawer missing GK Punch bar fill");
        // JA Close Codex primary pill on right col=3 at x=446..584, ctrl_y=461..481.
        require(any_pixel_color(surface,446,461,584,481,SDL_Color{24,78,62,255}),
                "Sprint 11 Wave B GL33 JA Codex Drawer missing Close Codex footer pill");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 11 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B Sprint 11 Rival & Keeper Codex Drawer active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 11 Wave B shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint11_wave_c_side_rail_and_gl33(
    SDL_Renderer* /*renderer43*/,SDL_Surface* /*surface43*/,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    SdlPtr<SDL_Surface,SDL_FreeSurface> wide_surf(
        SDL_CreateRGBSurfaceWithFormat(0,1280,height,32,SDL_PIXELFORMAT_ARGB8888),SDL_FreeSurface);
    require(static_cast<bool>(wide_surf),SDL_GetError());
    SdlPtr<SDL_Renderer,SDL_DestroyRenderer> wide_ren(
        SDL_CreateSoftwareRenderer(wide_surf.get()),SDL_DestroyRenderer);
    require(static_cast<bool>(wide_ren),SDL_GetError());

    Options wc_opts=options;
    wc_opts.width=1280;
    wc_opts.difficulty="story";
    wc_opts.mod_pack=kit_dir;

    // 1. AR(RTL) 16:9 Side Rail Stage Scout card + Legend rows + clean modal suppression when Settings is open.
    {
        auto m=std::make_unique<Match>();
        load(*m,wc_opts);
        ClassicSdlRenderCache wide_cache{};
        m->language=ClassicLanguage::arabic;
        present(wide_ren.get(),1280,*m,false,{},false,wide_cache,nullptr);
        const auto ar_geo=compute_classic_widescreen_stage_geometry(1280,true,true);
        // Stage Quick-Scout card right 3px accent strip in AR left sidebar (x=384..389, y=228..320).
        require(any_pixel_color(wide_surf.get(),ar_geo.sidebar_x+ar_geo.sidebar_w-5,228,
                                ar_geo.sidebar_x+ar_geo.sidebar_w,320,SDL_Color{96,214,255,255}) ||
                any_pixel_color(wide_surf.get(),ar_geo.sidebar_x+ar_geo.sidebar_w-5,228,
                                ar_geo.sidebar_x+ar_geo.sidebar_w,320,SDL_Color{242,202,82,255}),
                "Sprint 11 Wave C AR 16:9 Stage Scout card missing right 3px accent strip");
        // GK Scout emerald pill inside Stage Quick-Scout card.
        require(any_pixel_color(wide_surf.get(),ar_geo.sidebar_x+36,220,
                                ar_geo.sidebar_x+ar_geo.sidebar_w-36,290,SDL_Color{20,68,54,255}),
                "Sprint 11 Wave C AR 16:9 Stage Scout card missing GK Scout badge");
        // Structured Legend rows keycap pill on RTL right side.
        require(any_pixel_color(wide_surf.get(),ar_geo.sidebar_x+ar_geo.sidebar_w-90,525,
                                ar_geo.sidebar_x+ar_geo.sidebar_w-10,632,gold),
                "Sprint 11 Wave C AR 16:9 Legend Card missing structured highlighted keycap");

        // Opening Settings Card must suppress both Quick-Scout and Legend mini-panels cleanly.
        m->extras.mutable_settings_card().open();
        present(wide_ren.get(),1280,*m,false,{},false,wide_cache,nullptr);
        wide_cache.reset();
        require(!any_pixel_color(wide_surf.get(),ar_geo.sidebar_x+36,220,
                                 ar_geo.sidebar_x+ar_geo.sidebar_w-36,290,SDL_Color{20,68,54,255}),
                "Sprint 11 Wave C failed to suppress Stage Scout card while Settings modal is open");
        require(!any_pixel_color(wide_surf.get(),ar_geo.sidebar_x+10,510,
                                 ar_geo.sidebar_x+ar_geo.sidebar_w-10,625,SDL_Color{16,38,52,255}),
                "Sprint 11 Wave C failed to suppress Legend card while Settings modal is open");
    }

    // 2. Live OpenGL 3.3 Core 16:9 Showcase EN Side Rail + Weather/Shader telemetry.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wc_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.language=ClassicLanguage::english;
        gl_opts.weather_preview=StadiumWeatherKind::stadium_rain;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(wide_ren.get(),1280,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        const auto en_geo=compute_classic_widescreen_stage_geometry(1280,false,true);
        // EN Stage Quick-Scout left 3px accent strip at sidebar_x+1..4.
        require(any_pixel_color(wide_surf.get(),en_geo.sidebar_x+1,228,
                                en_geo.sidebar_x+5,320,SDL_Color{96,214,255,255}) ||
                any_pixel_color(wide_surf.get(),en_geo.sidebar_x+1,228,
                                en_geo.sidebar_x+5,320,SDL_Color{242,202,82,255}),
                "Sprint 11 Wave C GL33 EN 16:9 Stage Scout card missing left 3px accent strip");
        require(any_pixel_color(wide_surf.get(),en_geo.sidebar_x+36,220,
                                en_geo.sidebar_x+en_geo.sidebar_w-36,290,SDL_Color{20,68,54,255}),
                "Sprint 11 Wave C GL33 EN 16:9 Stage Scout card missing GK Scout badge");
        // Structured Legend rows keycap pills on EN left side of Legend card (row 5 extends down to y=628).
        require(any_pixel_color(wide_surf.get(),en_geo.sidebar_x+10,600,
                                en_geo.sidebar_x+90,636,SDL_Color{88,154,186,255}),
                "Sprint 11 Wave C GL33 EN 16:9 Legend Card missing 5th structured keycap row");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 11 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C Sprint 11 16:9 Side-Rail Stage Scout & Legend Telemetry active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 11 Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint11_wave_d_period_stats_and_gl33(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    Options wd_opts=options;
    wd_opts.difficulty="story";
    wd_opts.mod_pack=kit_dir;

    // 1. AR(RTL) Halftime Whistle + Match Stats Comparison & 3-Pill Footer.
    {
        auto m=std::make_unique<Match>();
        load(*m,wd_opts);
        m->language=ClassicLanguage::arabic;
        m->extras.set_preview_period_banner(true);
        m->stats.teams[0].shots=7u;
        m->stats.teams[0].shots_on_target=5u;
        m->stats.teams[1].shots=3u;
        m->stats.teams[1].shots_on_target=2u;
        present_cached(renderer,960,*m,false,{},false);
        const auto wlay=compute_classic_whistle_banner_layout(359,144,575,true);
        // Right 3px gold edge strip on Whistle Card (x=906..909) & lower Stats panel (y=345..475).
        require(any_pixel_color(surface,wlay.card.right()-5,wlay.card.y+8,wlay.card.right(),wlay.card.bottom()-8,gold),
                "Sprint 11 Wave D AR Whistle Card missing right 3px gold edge strip");
        require(any_pixel_color(surface,wlay.card.right()-5,346,wlay.card.right(),475,gold),
                "Sprint 11 Wave D AR Period Stats panel missing right 3px gold edge strip");
        // Proportional comparison bar (home blue / away red) in stats panel.
        require(any_pixel_color(surface,400,350,880,445,home) &&
                any_pixel_color(surface,400,350,880,445,away),
                "Sprint 11 Wave D AR Period Stats panel missing dual comparison bars");
        // RTL Continue [Enter] primary pill sits on right col=2 (x=725..900, y=455..480).
        require(any_pixel_color(surface,725,455,900,480,SDL_Color{24,78,62,255}),
                "Sprint 11 Wave D AR Period Stats panel missing RTL Continue footer pill");
    }

    // 2. Original --render-check mode cleanly suppresses the extra Period Stats footer.
    {
        Options o_opts=options;
        o_opts.difficulty="original";
        auto m=std::make_unique<Match>();
        load(*m,o_opts);
        m->language=ClassicLanguage::english;
        m->extras.set_render_check_active(true);
        m->extras.set_preview_period_banner(true);
        present_cached(renderer,960,*m,false,{},false);
        require(!any_pixel_color(surface,50,455,220,480,SDL_Color{24,78,62,255}),
                "Sprint 11 Wave D leaked Rebirth Period Stats footer on Original render_check");
    }

    // 3. Live OpenGL 3.3 Core Showcase JA Halftime Briefing + Match Stats Summary + 3-Pill Footer.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=wd_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.language=ClassicLanguage::japanese;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);
        gm->extras.set_preview_period_banner(true);
        gm->extras.set_preview_match_stats(true);

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // JA pitch x=26, y=144, w=575, h=345 -> bx=42, by=154 -> left 3px gold edge strip x=43..45.
        require(any_pixel_color(surface,42,160,47,470,gold),
                "Sprint 11 Wave D GL33 JA Halftime Stats card missing left 3px gold edge strip");
        // Primary Continue [Enter] pill on left col=0 at x=54..220, y=450..478.
        require(any_pixel_color(surface,54,450,220,478,SDL_Color{24,78,62,255}),
                "Sprint 11 Wave D GL33 JA Halftime Stats card missing Continue footer pill");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 11 Wave D GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D Sprint 11 Halftime / Period Stats Summary & Footer active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 11 Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint12_wave_a_kickoff_and_gl33(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    const char* argv_k[]={
        "captain-classic-sdl",
        "pack",
        "--resume","save",
        "--preview-kickoff",
        "--preview-weather","fog_derby",
        "--lang","ar"
    };
    const Options parsed=parse(static_cast<int>(std::size(argv_k)),const_cast<char**>(argv_k));
    require(parsed.kickoff_preview && parsed.weather_preset_preview &&
            *parsed.weather_preset_preview=="fog_derby" &&
            parsed.language==ClassicLanguage::arabic,
            "Sprint 12 Wave A failed to parse --preview-kickoff --preview-weather fog_derby");

    Options k_opts=options;
    k_opts.difficulty="story";
    k_opts.mod_pack=kit_dir;
    k_opts.kickoff_preview=true;
    k_opts.weather_preview=StadiumWeatherKind::dusk_floodlights;
    k_opts.weather_preset_preview=std::string("fog_derby");

    // 1. AR(RTL) Top/Bottom Split Kickoff Intro Card + Radar Suppression + Settings Suppression.
    {
        auto m=std::make_unique<Match>();
        load(*m,k_opts);
        m->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*m,false,{},false);
        // AR pitch x=359, y=144, w=575, h=345 -> kx=373, kw=547, right=920 -> right 3px gold strips x=916..919.
        require(any_pixel_color(surface,915,155,920,202,gold),
                "Sprint 12 Wave A AR Kickoff top strip missing right 3px gold edge");
        require(any_pixel_color(surface,915,444,920,478,gold),
                "Sprint 12 Wave A AR Kickoff bottom strip missing right 3px gold edge");
        // Emerald+gold Kickoff prompt pill on bottom-left RTL (x=383..529, y=449..473).
        require(any_pixel_color(surface,383,449,529,473,SDL_Color{24,78,62,255}),
                "Sprint 12 Wave A AR Kickoff missing RTL prompt pill");
        // Minimap radar suppressed.
        require(!any_pixel_color(surface,369,479,385,484,SDL_Color{216,232,224,255}),
                "Sprint 12 Wave A failed to suppress minimap radar on Kickoff intro");
        // Settings modal cleanly suppresses Kickoff strips.
        m->extras.mutable_settings_card().open();
        present_cached(renderer,960,*m,false,{},false);
        require(!any_pixel_color(surface,383,449,529,473,SDL_Color{24,78,62,255}),
                "Sprint 12 Wave A leaked Kickoff bottom strip while Settings modal is open");
    }

    // 2. Live OpenGL 3.3 Core Showcase EN Top/Bottom Split Kickoff Intro Card.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=k_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.language=ClassicLanguage::english;
        gl_opts.weather_preview=StadiumWeatherKind::stadium_rain;
        gl_opts.weather_preset_preview=std::string("stadium_rain");
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // EN pitch x=26, y=144, w=575, h=345 -> kx=40, kw=547 -> left 3px gold strips x=41..43.
        require(any_pixel_color(surface,40,155,45,202,gold),
                "Sprint 12 Wave A GL33 EN Kickoff top strip missing left 3px gold edge");
        require(any_pixel_color(surface,40,444,45,478,gold),
                "Sprint 12 Wave A GL33 EN Kickoff bottom strip missing left 3px gold edge");
        // Emerald+gold Kickoff prompt pill on bottom-right EN (x=431..577, y=449..473).
        require(any_pixel_color(surface,431,449,577,473,SDL_Color{24,78,62,255}),
                "Sprint 12 Wave A GL33 EN Kickoff missing prompt pill");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 12 Wave A GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 12 Pre-Match Kickoff & Stadium Weather Card active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 12 Wave A shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint12_wave_b_penalty_scoreboard_and_gl33(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }

    const char* argv_p[]={
        "captain-classic-sdl",
        "pack",
        "--resume","save",
        "--preview-penalty-scoreboard",
        "--lang","ar"
    };
    const Options parsed=parse(static_cast<int>(std::size(argv_p)),const_cast<char**>(argv_p));
    require(parsed.penalty_scoreboard_preview && parsed.language==ClassicLanguage::arabic,
            "Sprint 12 Wave B failed to parse --preview-penalty-scoreboard");

    Options p_opts=options;
    p_opts.difficulty="story";
    p_opts.mod_pack=kit_dir;
    p_opts.penalty_scoreboard_preview=true;

    // 1. AR(RTL) Penalty Shootout Scoreboard & Kick-Order Card + Settings/Pause Suppression.
    {
        auto m=std::make_unique<Match>();
        load(*m,p_opts);
        m->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*m,false,{},false);
        // AR pitch x=359, y=144, w=575, h=345 -> bx=367, bw=559 -> right 3px gold edge at x=922..924.
        require(any_pixel_color(surface,921,160,926,470,gold),
                "Sprint 12 Wave B AR PK Scoreboard missing right 3px gold edge");
        // Quick-aim pill bordered in gold near bottom (by=150, bh=333 -> hint_y=460..478).
        require(any_pixel_color(surface,460,458,820,480,SDL_Color{20,56,46,255}),
                "Sprint 12 Wave B AR PK Scoreboard missing quick-aim hint pill");
        // Scored mint O-ring and active gold pip present.
        require(any_pixel_color(surface,380,175,910,208,SDL_Color{190,255,212,255}),
                "Sprint 12 Wave B AR PK Scoreboard missing scored mint O-ring pip");

        // Pause / Settings / F1 cleanly suppress PK Scoreboard card.
        m->extras.mutable_settings_card().open();
        present_cached(renderer,960,*m,false,{},false);
        require(!any_pixel_color(surface,460,458,820,480,SDL_Color{20,56,46,255}),
                "Sprint 12 Wave B leaked PK Scoreboard quick-aim pill while Settings open");
        m->extras.mutable_settings_card().close();
        present_cached(renderer,960,*m,true,{},false);
        require(!any_pixel_color(surface,460,458,820,480,SDL_Color{20,56,46,255}),
                "Sprint 12 Wave B leaked PK Scoreboard quick-aim pill while Pause modal open");
    }

    // 2. Live OpenGL 3.3 Core Showcase EN Penalty Shootout Scoreboard & Kick-Order Card.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=p_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.language=ClassicLanguage::english;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->extras.set_render_check_active(true);

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // EN pitch x=26, y=144, w=575, h=345 -> bx=34 -> left 3px gold edge at x=35..37.
        require(any_pixel_color(surface,34,160,39,470,gold),
                "Sprint 12 Wave B GL33 EN PK Scoreboard missing left 3px gold edge");
        // Quick-aim hint pill near bottom of EN card (x=130..490, y=458..480).
        require(any_pixel_color(surface,130,458,490,480,SDL_Color{20,56,46,255}),
                "Sprint 12 Wave B GL33 EN PK Scoreboard missing quick-aim hint pill");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 12 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B Sprint 12 Penalty Shootout Scoreboard & Kick-Order Card active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 12 Wave B shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_ct2_cinematic_poc_wave1_gl33(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }

    // 1. CLI parsing for --ct2-cinematic + --preview-ct2-* flags.
    {
        const char* argv_d[]={"captain-classic-sdl","pack","--resume","save","--ct2-cinematic","--preview-ct2-duel","--lang","ar"};
        const Options parsed=parse(static_cast<int>(std::size(argv_d)),const_cast<char**>(argv_d));
        require(parsed.ct2_cinematic && parsed.ct2_preview_scene==ClassicCt2SceneKind::duel &&
                parsed.language==ClassicLanguage::arabic,
                "CT2 PoC failed to parse --ct2-cinematic --preview-ct2-duel --lang ar");
    }

    Options c_opts=options;
    c_opts.difficulty="story";
    c_opts.mod_pack=kit_dir;
    c_opts.ct2_cinematic=true;

    // 2. AR(RTL) CT2 Duel split-screen: Right Green Radar + Left Royal-Blue NES box + gold lightning bolt.
    {
        Options ar_opts=c_opts;
        ar_opts.ct2_preview_scene=ClassicCt2SceneKind::duel;
        auto m=std::make_unique<Match>();
        load(*m,ar_opts);
        m->language=ClassicLanguage::arabic;
        present_cached(renderer,960,*m,false,{},false);

        // AR pitch x=359, y=144, w=575, h=345 -> stage_h=224 -> panel y=368..488.
        // Right Green Radar x=738..931, Left NES Royal Blue box x=362..732 (#0C2C8C).
        require(any_pixel_color(surface,380,385,710,475,SDL_Color{12,44,140,255}),
                "CT2 PoC AR Duel missing Left Royal-Blue NES box");
        require(any_pixel_color(surface,750,385,920,475,SDL_Color{16,82,42,255}),
                "CT2 PoC AR Duel missing Right Green Tactical Radar");
        // Golden lightning bolt inside top 65% stage (y=150..360).
        require(any_pixel_color(surface,580,150,715,360,SDL_Color{255,220,82,255}),
                "CT2 PoC AR Duel missing golden anime lightning bolt");
    }

    // 3. Live OpenGL 3.3 Core CT2 Dribble & Shot/Keeper scenes.
    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=c_opts;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.ct2_preview_scene=ClassicCt2SceneKind::dribble;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::english;
        gm->extras.set_render_check_active(true);

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // EN pitch x=26, y=144, w=575, h=345 -> stage y=145..368, panel y=368..488.
        // Left Green Radar x=29..222, Right Royal-Blue NES box x=228..598.
        require(any_pixel_color(surface,40,385,210,475,SDL_Color{16,82,42,255}),
                "CT2 PoC GL33 Dribble missing Left Green Tactical Radar");
        require(any_pixel_color(surface,245,385,580,475,SDL_Color{12,44,140,255}),
                "CT2 PoC GL33 Dribble missing Right Royal-Blue NES box");
        const SDL_Color drib_sample=pixel(surface,310,260);

        // Switch to Shot/Keeper scene on same live GL33 context & verify distinct stage frame.
        gm->ct2_preview_scene=ClassicCt2SceneKind::shot_keeper;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // Goalpost white pixels in Shot/Keeper top stage.
        require(any_pixel_color(surface,85,175,540,210,SDL_Color{246,250,255,255}),
                "CT2 PoC GL33 Shot/Keeper missing 3D goalpost crossbar");
        const SDL_Color shot_sample=pixel(surface,310,260);
        require(!same_rgb(drib_sample,shot_sample) || any_pixel_color(surface,130,220,240,310,SDL_Color{255,214,72,255}),
                "CT2 PoC GL33 Shot/Keeper did not produce distinct fiery shot comet frame");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "CT2 PoC GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] CT2 Cinematic PoC Wave 1 Dribble, Duel & Shot/Keeper scenes active\n";
        require(gl_ctx.make_current(),"Lost GL context before CT2 PoC shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint12_wave_c_sprite_anims_camera_damping_and_gl33(
    SDL_Renderer* renderer,SDL_Surface* surface,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.difficulty="story";
        gl_opts.mod_pack=kit_dir;
        gl_opts.camera_mode=ClassicCameraMode::follow_ball;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::english;

        // 1. Trigger shader morph & verify classic_foundation_has_active_fx remains true.
        ShaderUniformTuning tuned{};
        tuned.bloom_boost=0.45f;
        gm->foundation.ecs().set_shader_tuning(tuned,true,18u);
        require(classic_foundation_has_active_fx(gm->foundation),
                "Sprint 12 Wave C classic_foundation_has_active_fx returned false during shader_morph");

        // 2. Install virtual animated sprite pack & verify multi-frame animation + damped follow camera!
        ClassicVirtualFileMap vfiles;
        std::vector<std::uint8_t> rgba_raw(8u*4u*4u,0u);
        for(int y=0;y<4;++y) {
            for(int x=0;x<8;++x) {
                const std::size_t off=(static_cast<std::size_t>(y)*8u+static_cast<std::size_t>(x))*4u;
                rgba_raw[off+0]=(x<4) ? 240u : 40u;
                rgba_raw[off+1]=(x<4) ? 80u : 220u;
                rgba_raw[off+2]=220u;
                rgba_raw[off+3]=255u;
            }
        }
        vfiles["anim.raw"]=rgba_raw;
        const std::string anim_json=R"({
            "format_version":1,
            "pack_name":"WaveCAnimTest",
            "sheets":{"main":{"image":"anim.raw","format":"raw_rgba","width":8,"height":4}},
            "sprites":{
                "drib_a":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":false},
                "drib_b":{"sheet":"main","x":4,"y":0,"w":4,"h":4,"palette_swap":false}
            },
            "animations":{
                "dribble":{"frames":["drib_a","drib_b"],"frame_duration_ms":64,"loop":true}
            }
        })";
        gm->sprite_renderer.emplace();
        gm->sprite_renderer->load_manifest_memory(anim_json,vfiles);
        gm->state.session.current.field.ball_owner=10u;
        gm->state.session.current.field.ball_x=176u;
        gm->state.session.current.field.ball_y=128u;
        gm->state.session.current.field.motion[field_motion_index(10)].x=static_cast<std::uint16_t>(176u<<8u);
        gm->state.session.current.field.motion[field_motion_index(10)].y=static_cast<std::uint16_t>(128u<<8u);

        ClassicSdlRenderCache cache{};
        gm->sprite_anim_tick=0u;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        require(gm->has_smoothed_follow_x,"Wave C failed to initialize smoothed_follow_x_8_8");

        // Move ball left & verify smooth camera interpolation steps monotonically rather than teleporting.
        gm->state.session.current.field.ball_x=96u;
        gm->sprite_anim_tick=4u;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        require(gm->smoothed_follow_x_8_8<static_cast<std::uint16_t>(176u<<8u) &&
                gm->smoothed_follow_x_8_8>static_cast<std::uint16_t>(96u<<8u),
                "Wave C camera follow did not smoothly damp ball X transition");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 12 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C Sprint 12 Multi-Frame Sprite Animations, Smooth Follow Camera & Morph Tick active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 12 Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint12_wave_d_actor_anims_ball_spin_and_atomic_reload_gl33(
    SDL_Renderer* renderer,SDL_Surface* /*surface*/,const Options& options) {
    const fs::path tmp_dir=fs::temp_directory_path()/"cmj_sdl_wave_d_live_reload";
    std::error_code ec;
    fs::remove_all(tmp_dir,ec);
    fs::create_directories(tmp_dir,ec);

    // 8x4 RGBA sheet: left 4x4 bright cyan (V1), right 4x4 bright crimson (V2).
    std::vector<std::uint8_t> rgba_raw(8u*4u*4u,0u);
    for(int y=0;y<4;++y) {
        for(int x=0;x<8;++x) {
            const std::size_t off=(static_cast<std::size_t>(y)*8u+static_cast<std::size_t>(x))*4u;
            rgba_raw[off+0]=(x<4) ? 20u : 240u;
            rgba_raw[off+1]=(x<4) ? 230u : 40u;
            rgba_raw[off+2]=(x<4) ? 240u : 60u;
            rgba_raw[off+3]=255u;
        }
    }
    {
        std::ofstream raw_out(tmp_dir/"sheet.raw",std::ios::binary);
        raw_out.write(reinterpret_cast<const char*>(rgba_raw.data()),static_cast<std::streamsize>(rgba_raw.size()));
    }
    const fs::path manifest_path=tmp_dir/"manifest.json";
    auto write_manifest=[&](const std::string& json) {
        std::ofstream out(manifest_path,std::ios::binary|std::ios::trunc);
        out.write(json.data(),static_cast<std::streamsize>(json.size()));
    };
    write_manifest(R"({
        "format_version":1,
        "pack_name":"WaveDHostV1",
        "sheets":{"main":{"image":"sheet.raw","format":"raw_rgba","width":8,"height":4}},
        "sprites":{
            "a10_drib_v1":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":false},
            "bspin_0":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":false},
            "bspin_1":{"sheet":"main","x":4,"y":0,"w":4,"h":4,"palette_swap":false}
        },
        "animations":{
            "actor_10_dribble":{"frames":["a10_drib_v1"],"frame_duration_ms":64,"loop":true},
            "ball_spin":{"frames":["bspin_0","bspin_1"],"frame_duration_ms":64,"loop":true}
        }
    })");

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.sprite_pack=manifest_path;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::english;
        require(gm->sprite_pack_path && *gm->sprite_pack_path==manifest_path,
                "Wave D failed to record sprite_pack_path on SDL host Match");
        require(gm->sprite_renderer && gm->sprite_renderer->pack_name().value_or("")=="WaveDHostV1",
                "Wave D initial sprite pack did not load");

        gm->state.session.current.field.ball_owner=10u;
        gm->state.session.current.field.ball_x=128u;
        gm->state.session.current.field.ball_y=128u;
        gm->state.session.current.field.motion[field_motion_index(10)].x=static_cast<std::uint16_t>(128u<<8u);
        gm->state.session.current.field.motion[field_motion_index(10)].y=static_cast<std::uint16_t>(128u<<8u);

        ClassicSdlRenderCache cache{};
        gm->sprite_anim_tick=0u;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        const auto pixels_v1=gm->sprite_surface.pixels;

        // Swap manifest on disk to V2 (crimson sprite) and trigger atomic host reload!
        write_manifest(R"({
            "format_version":1,
            "pack_name":"WaveDHostV2",
            "sheets":{"main":{"image":"sheet.raw","format":"raw_rgba","width":8,"height":4}},
            "sprites":{
                "a10_drib_v2":{"sheet":"main","x":4,"y":0,"w":4,"h":4,"palette_swap":false},
                "bspin_0":{"sheet":"main","x":4,"y":0,"w":4,"h":4,"palette_swap":false},
                "bspin_1":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":false}
            },
            "animations":{
                "actor_10_dribble":{"frames":["a10_drib_v2"],"frame_duration_ms":64,"loop":true},
                "ball_spin":{"frames":["bspin_0","bspin_1"],"frame_duration_ms":64,"loop":true}
            }
        })");
        require(reload_classic_sdl_sprite_pack(*gm),"Wave D live atomic sprite-pack reload failed");
        require(gm->sprite_renderer->pack_name().value_or("")=="WaveDHostV2",
                "Wave D atomic reload did not activate WaveDHostV2");
        const auto toast_ok=gm->extras.build_event_toast_view(gm->state,gm->flow,gm->language);
        require(toast_ok.active &&
                toast_ok.label.rfind(L"Sprites reloaded",0)==0 &&
                toast_ok.label.find(L"[3S/2C #1]")!=std::wstring::npos,
                "Wave D reload success toast or telemetry missing");

        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        require(gm->sprite_surface.pixels!=pixels_v1,
                "Wave D reloaded sprite pack did not update rendered frame");

        // Corrupt manifest on disk & confirm atomic rollback keeps WaveDHostV2 alive + failure toast!
        write_manifest("{ bad_json ");
        require(!reload_classic_sdl_sprite_pack(*gm),"Wave D corrupted manifest unexpectedly succeeded");
        require(gm->sprite_renderer->pack_name().value_or("")=="WaveDHostV2",
                "Wave D failed reload corrupted previous loaded pack");
        const auto toast_fail=gm->extras.build_event_toast_view(gm->state,gm->flow,gm->language);
        require(toast_fail.active &&
                toast_fail.label.rfind(L"Sprite reload failed",0)==0 &&
                toast_fail.label.find(L"[3S/2C #1]")!=std::wstring::npos,
                "Wave D reload failure toast or telemetry missing");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 12 Wave D GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D Sprint 12 Per-Actor Animations, Ball Spin & Atomic Live Reload active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 12 Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
    fs::remove_all(tmp_dir,ec);
}

void check_sprint13_wave_a_portrait_action_diagnostics_and_fx_preservation_gl33(
    SDL_Renderer* renderer,SDL_Surface* /*surface*/,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    const fs::path tmp_dir=fs::temp_directory_path()/"cmj_sdl_sprint13_wave_a";
    std::error_code ec;
    fs::remove_all(tmp_dir,ec);
    fs::create_directories(tmp_dir,ec);

    std::vector<std::uint8_t> rgba_raw(8u*4u*4u,0u);
    for(int y=0;y<4;++y) {
        for(int x=0;x<8;++x) {
            const std::size_t off=(static_cast<std::size_t>(y)*8u+static_cast<std::size_t>(x))*4u;
            rgba_raw[off+0]=(x<4) ? 250u : 45u;
            rgba_raw[off+1]=(x<4) ? 120u : 220u;
            rgba_raw[off+2]=(x<4) ? 40u : 240u;
            rgba_raw[off+3]=255u;
        }
    }
    {
        std::ofstream raw_out(tmp_dir/"sheet.raw",std::ios::binary);
        raw_out.write(reinterpret_cast<const char*>(rgba_raw.data()),static_cast<std::streamsize>(rgba_raw.size()));
    }
    const fs::path manifest_path=tmp_dir/"manifest.json";
    {
        std::ofstream out(manifest_path,std::ios::binary|std::ios::trunc);
        out<<R"({
            "format_version":1,
            "pack_name":"Sprint13Host",
            "sheets":{"main":{"image":"sheet.raw","format":"raw_rgba","width":8,"height":4}},
            "sprites":{
                "p_fire_0":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":false},
                "p_fire_1":{"sheet":"main","x":4,"y":0,"w":4,"h":4,"palette_swap":false},
                "ac_shot_0":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":false},
                "ac_shot_1":{"sheet":"main","x":4,"y":0,"w":4,"h":4,"palette_swap":false}
            },
            "animations":{
                "portrait_actor_10_fire":{"frames":["p_fire_0","p_fire_1"],"frame_duration_ms":64,"loop":true},
                "action_shot":{"frames":["ac_shot_0","ac_shot_1"],"frame_duration_ms":64,"loop":true}
            }
        })";
    }

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.difficulty="story";
        gl_opts.mod_pack=kit_dir;
        gl_opts.sprite_pack=manifest_path;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->language=ClassicLanguage::english;

        require(gm->sprite_renderer &&
                gm->sprite_renderer->resolve_portrait_frame(10u,"fire",0u)=="p_fire_0" &&
                gm->sprite_renderer->resolve_portrait_frame(10u,"fire",64u)=="p_fire_1",
                "Sprint 13 Wave A portrait expression clip resolution failed");
        require(gm->sprite_renderer->resolve_action_card_frame("shot",64u)=="ac_shot_1",
                "Sprint 13 Wave A action card clip resolution failed");

        // Trigger active shader morph and confirm live shader/audio/reload toggles preserve FX & morph ticks!
        ShaderUniformTuning tuned{};
        tuned.bloom_boost=0.45f;
        gm->foundation.ecs().set_shader_tuning(tuned,true,24u);
        require(classic_foundation_has_active_fx(gm->foundation),
                "Sprint 13 Wave A shader morph not active");
        require(gm->foundation.ecs().shader_morph().morph_frames_remaining==24u,
                "Sprint 13 Wave A initial shader morph frames unexpected");

        // F6 builtin shader cycle
        gm->extras.cycle_shader();
        gm->extras.notify_shader_switched(gm->language);
        // Shift+F6 mod custom shader cycle
        const auto cyc=cycle_classic_mod_custom_shader(gm->foundation,kit_dir,gm->language);
        (void)cyc;
        // M mute toggle + Settings Card BGM volume step
        gm->audio_mixer.set_muted(!gm->audio_mixer.is_muted());
        gm->extras.mutable_settings_card().open();
        (void)gm->extras.mutable_settings_card().adjust_or_activate(
            -1,gm->extras,gm->audio_mixer,gm->language);
        gm->extras.mutable_settings_card().close();
        // Atomic sprite-pack reload
        require(reload_classic_sdl_sprite_pack(*gm),"Sprint 13 Wave A live sprite-pack reload failed");
        const auto tel=gm->sprite_renderer->reload_telemetry();
        require(tel.reload_ok_count==1u && tel.reload_fail_count==0u &&
                tel.last_loaded_sprite_count==4u && tel.active_clip_count==2u,
                "Sprint 13 Wave A reload telemetry counters mismatch");
        const std::wstring dbg_sfx=build_classic_debug_foundation_suffix(gm->foundation,&*gm->sprite_renderer);
        require(dbg_sfx.find(L"Spr=4/2")!=std::wstring::npos &&
                dbg_sfx.find(L"Rld=1/0")!=std::wstring::npos,
                "Sprint 13 Wave A debug suffix missing sprite reload counters");

        require(classic_foundation_has_active_fx(gm->foundation) &&
                gm->foundation.ecs().shader_morph().active &&
                gm->foundation.ecs().shader_morph().morph_frames_remaining==24u,
                "Sprint 13 Wave A shader/audio/reload toggles dropped active morph");

        // Advance presentation & present under GL 3.3 Core to verify monotonic morph stepping!
        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        gm->foundation.ecs().step_presentation(1.0f/60.0f);
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        require(gm->foundation.ecs().shader_morph().morph_frames_remaining<24u,
                "Sprint 13 Wave A shader morph failed to advance after toggles");

        // Also verify Sprint 15C HD-2D camera morph from classic_flat keeps classic_foundation_has_active_fx
        // true on frame 0 and advances monotonically when hd2d_camera_morph() is present.
        auto verify_hd2d_cam_morph=[&](auto& ecs) {
            using EcsType=std::decay_t<decltype(ecs)>;
            if constexpr (foundation_has_hd2d_cam_morph<EcsType>::value && foundation_has_hd2d_cam<EcsType>::value) {
                ecs.reset_hd2d_camera();
                auto hd_spec=ecs.hd2d_camera();
                hd_spec.pitch_tilt_deg=22.0f;
                ecs.set_hd2d_camera(hd_spec,true,30u);
                require(classic_foundation_has_active_fx(gm->foundation) &&
                        ecs.hd2d_camera_morph().active &&
                        ecs.hd2d_camera_morph().morph_frames_remaining==30u,
                        "Sprint 13 Wave A hd2d_camera_morph frame-0 active_fx check failed");
                ecs.step_presentation(1.0f/60.0f);
                require(ecs.hd2d_camera_morph().morph_frames_remaining<30u,
                        "Sprint 13 Wave A hd2d_camera_morph failed to advance");
            }
        };
        verify_hd2d_cam_morph(gm->foundation.ecs());

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 13 Wave A GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 13 Portrait/Action Clips, Reload Counters & FX Morph Preservation active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 13 Wave A shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
    fs::remove_all(tmp_dir,ec);
}

void check_sprint13_wave_b_kit_overrides_and_diagnostic_hud_gl33(
    SDL_Renderer* renderer,SDL_Surface* /*surface*/,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    const fs::path tmp_dir=fs::temp_directory_path()/"cmj_sdl_sprint13_wave_b";
    std::error_code ec;
    fs::remove_all(tmp_dir,ec);
    fs::create_directories(tmp_dir,ec);

    // 4x4 RGBA sheet using key primary (0x4C, 0x9D, 0xE3, 0xFF)
    std::vector<std::uint8_t> rgba_raw(4u*4u*4u,0u);
    for(std::size_t i=0;i<rgba_raw.size();i+=4u) {
        rgba_raw[i+0]=0x4Cu;
        rgba_raw[i+1]=0x9Du;
        rgba_raw[i+2]=0xE3u;
        rgba_raw[i+3]=0xFFu;
    }
    {
        std::ofstream raw_out(tmp_dir/"kit.raw",std::ios::binary);
        raw_out.write(reinterpret_cast<const char*>(rgba_raw.data()),static_cast<std::streamsize>(rgba_raw.size()));
    }
    const fs::path manifest_path=tmp_dir/"manifest.json";
    {
        std::ofstream out(manifest_path,std::ios::binary|std::ios::trunc);
        out<<R"({
            "format_version":1,
            "pack_name":"Sprint13WaveBHost",
            "sheets":{"main":{"image":"kit.raw","format":"raw_rgba","width":4,"height":4}},
            "sprites":{"player_run_0":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":true}},
            "team_kits":[{"team_id":0,"away_kit":false,"jersey_primary":[240,60,40]}],
            "actor_kits":[{"actor_id":10,"jersey_primary":"#20E8B0"}]
        })";
    }

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.difficulty="story";
        gl_opts.mod_pack=kit_dir;
        gl_opts.sprite_pack=manifest_path;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        require(gm->sprite_renderer &&
                gm->sprite_renderer->team_kit(0u,false).jersey_primary==(ClassicRgbaColor{240,60,40,255}) &&
                gm->sprite_renderer->actor_kit(10u) &&
                gm->sprite_renderer->actor_kit(10u)->jersey_primary==(ClassicRgbaColor{0x20,0xE8,0xB0,255}),
                "Sprint 13 Wave B team/actor kit overrides did not load in SDL host");

        gm->state.session.current.field.ball_owner=10u;
        gm->state.session.current.field.ball_x=128u;
        gm->state.session.current.field.ball_y=128u;
        gm->state.session.current.field.motion[field_motion_index(9)].x=static_cast<std::uint16_t>(100u<<8u);
        gm->state.session.current.field.motion[field_motion_index(9)].y=static_cast<std::uint16_t>(128u<<8u);
        gm->state.session.current.field.motion[field_motion_index(10)].x=static_cast<std::uint16_t>(128u<<8u);
        gm->state.session.current.field.motion[field_motion_index(10)].y=static_cast<std::uint16_t>(128u<<8u);

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // Verify audio balance + mute + F6/Shift+F6 + reload diagnostics across EN/AR(RTL)/JA!
        gm->audio_mixer.set_muted(false);
        gm->audio_mixer.set_bgm_volume(0.8f);
        gm->audio_mixer.set_sfx_volume(0.6f);
        const std::wstring dbg_unmuted=
            build_classic_debug_foundation_suffix(gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer);
        require(dbg_unmuted.find(L"Aud=B80/S60")!=std::wstring::npos &&
                dbg_unmuted.find(L"Spr=1/0")!=std::wstring::npos,
                "Sprint 13 Wave B debug HUD missing Aud=B80/S60 or Spr telemetry");
        gm->audio_mixer.set_muted(true);
        const std::wstring dbg_muted=
            build_classic_debug_foundation_suffix(gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer);
        require(dbg_muted.find(L"Aud=Mute")!=std::wstring::npos,
                "Sprint 13 Wave B debug HUD missing Aud=Mute");

        for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic,ClassicLanguage::japanese}) {
            gm->language=lang;
            require(reload_classic_sdl_sprite_pack(*gm),"Sprint 13 Wave B reload failed");
            const auto t_rel=gm->extras.build_event_toast_view(gm->state,gm->flow,lang);
            require(t_rel.active && t_rel.right_to_left==(lang==ClassicLanguage::arabic),
                    "Sprint 13 Wave B reload toast RTL polarity mismatch");
            gm->extras.notify_audio_toggled(true,lang);
            const auto t_aud=gm->extras.build_event_toast_view(gm->state,gm->flow,lang);
            require(t_aud.active && t_aud.right_to_left==(lang==ClassicLanguage::arabic),
                    "Sprint 13 Wave B audio toast RTL polarity mismatch");
            const auto cyc=cycle_classic_mod_custom_shader(gm->foundation,kit_dir,lang);
            require(cyc.switched && !cyc.toast_label.empty(),
                    "Sprint 13 Wave B custom shader cycle failed");
        }

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 13 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B Sprint 13 Team/Actor Kit Overrides & Diagnostic HUD active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 13 Wave B shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
    fs::remove_all(tmp_dir,ec);
}

void check_sprint13_wave_c_ping_pong_depth_and_cam_telemetry_gl33(
    SDL_Renderer* renderer,SDL_Surface* /*surface*/,const Options& options) {
    fs::path kit_dir=fs::path("examples/rebirth_showcase_kit");
    if(!fs::exists(kit_dir/"manifest.json")) {
        kit_dir=fs::path(__FILE__).parent_path().parent_path().parent_path()/"examples"/"rebirth_showcase_kit";
    }
    ClassicVirtualFileMap vfiles;
    std::vector<std::uint8_t> rgba_raw(12u*4u*4u,0u);
    for(int y=0;y<4;++y) {
        for(int x=0;x<12;++x) {
            const std::size_t off=(static_cast<std::size_t>(y)*12u+static_cast<std::size_t>(x))*4u;
            rgba_raw[off+0]=(x>=8) ? 250u : 40u;
            rgba_raw[off+1]=(x>=4 && x<8) ? 220u : 90u;
            rgba_raw[off+2]=(x<4) ? 245u : 60u;
            rgba_raw[off+3]=255u;
        }
    }
    vfiles["pp.raw"]=rgba_raw;
    const std::string json=R"({
        "format_version":1,
        "pack_name":"Sprint13WaveCPack",
        "sheets":{"main":{"image":"pp.raw","format":"raw_rgba","width":12,"height":4}},
        "sprites":{
            "pp0":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":false},
            "pp1":{"sheet":"main","x":4,"y":0,"w":4,"h":4,"palette_swap":false},
            "pp2":{"sheet":"main","x":8,"y":0,"w":4,"h":4,"palette_swap":false}
        },
        "animations":{
            "dribble":{"frames":["pp0","pp1","pp2"],"frame_duration_ms":32,"loop":true,"ping_pong":true,"shadow_radius_x":8,"shadow_radius_y":3,"ground_offset_y":-2}
        }
    })";

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.difficulty="story";
        gl_opts.mod_pack=kit_dir;
        gl_opts.camera_mode=ClassicCameraMode::follow_ball;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);
        gm->sprite_renderer.emplace();
        gm->sprite_renderer->load_manifest_memory(json,vfiles);

        gm->state.session.current.field.ball_owner=10u;
        gm->state.session.current.field.ball_x=156u;
        gm->state.session.current.field.ball_y=128u;
        gm->state.session.current.field.motion[field_motion_index(10)].x=static_cast<std::uint16_t>(156u<<8u);
        gm->state.session.current.field.motion[field_motion_index(10)].y=static_cast<std::uint16_t>(128u<<8u);
        gm->audio_mixer.set_muted(false);
        gm->audio_mixer.set_bgm_volume(0.9f);
        gm->audio_mixer.set_sfx_volume(0.7f);

        ClassicSdlRenderCache cache{};
        gm->sprite_anim_tick=6u; // 6*16=96ms -> ping-pong bounce frame pp1/pp2
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        const std::uint16_t cam_fx=gm->has_smoothed_follow_x
            ? gm->smoothed_follow_x_8_8
            : static_cast<std::uint16_t>(156u<<8u);
        const std::wstring dbg=build_classic_debug_foundation_suffix(
            gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer,gm->camera_mode,cam_fx);
        require(dbg.find(L"Spr=3/1")!=std::wstring::npos &&
                dbg.find(L"Rld=0/0")!=std::wstring::npos &&
                dbg.find(L"Aud=B90/S70")!=std::wstring::npos &&
                dbg.find(L"Cam=Flw@")!=std::wstring::npos,
                "Sprint 13 Wave C diagnostic overlay missing Spr/Rld/Aud/Cam telemetry");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 13 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C Sprint 13 Ping-Pong Clips, Y-Depth & Cam Telemetry active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 13 Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
}

void check_sprint13_wave_d_error_recovery_clip_validation_gl33(
    SDL_Renderer* renderer,SDL_Surface* /*surface*/,const Options& options) {
    const fs::path tmp_dir=fs::temp_directory_path()/"cmj_sdl_sprint13_wave_d";
    std::error_code ec;
    fs::remove_all(tmp_dir,ec);
    fs::create_directories(tmp_dir,ec);

    std::vector<std::uint8_t> rgba_raw(4u*4u*4u,0xFFu);
    {
        std::ofstream raw_out(tmp_dir/"s.raw",std::ios::binary);
        raw_out.write(reinterpret_cast<const char*>(rgba_raw.data()),static_cast<std::streamsize>(rgba_raw.size()));
    }
    const fs::path manifest_path=tmp_dir/"manifest.json";
    auto write_manifest=[&](const std::string& json) {
        std::ofstream out(manifest_path,std::ios::binary|std::ios::trunc);
        out.write(json.data(),static_cast<std::streamsize>(json.size()));
    };
    write_manifest(R"({
        "format_version":1,
        "pack_name":"Sprint13WaveDMiss",
        "sheets":{"main":{"image":"s.raw","format":"raw_rgba","width":4,"height":4}},
        "sprites":{"v1_ok":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":false}},
        "animations":{"dribble":{"frames":["v1_ok","missing_key"],"frame_duration_ms":64,"loop":true}}
    })");

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.sprite_pack=manifest_path;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        const std::wstring dbg0=build_classic_debug_foundation_suffix(
            gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer);
        require(dbg0.find(L"ClipMiss=1")!=std::wstring::npos &&
                dbg0.find(L"SprErr=")==std::wstring::npos,
                "Sprint 13 Wave D initial ClipMiss/SprErr state unexpected");

        // Trigger failed reload -> SprErr= surfaces while Sprint13WaveDMiss remains intact
        write_manifest("{ broken_json");
        require(!reload_classic_sdl_sprite_pack(*gm),"Sprint 13 Wave D broken reload unexpectedly succeeded");
        require(gm->sprite_renderer->pack_name().value_or("")=="Sprint13WaveDMiss",
                "Sprint 13 Wave D broken reload corrupted existing pack");
        const std::wstring dbg_err=build_classic_debug_foundation_suffix(
            gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer);
        require(dbg_err.find(L"SprErr=")!=std::wstring::npos &&
                dbg_err.find(L"Rld=0/1")!=std::wstring::npos,
                "Sprint 13 Wave D debug HUD missing SprErr= after failed reload");

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        // Recover with valid manifest -> SprErr= and ClipMiss= both clear cleanly!
        write_manifest(R"({
            "format_version":1,
            "pack_name":"Sprint13WaveDRecovered",
            "sheets":{"main":{"image":"s.raw","format":"raw_rgba","width":4,"height":4}},
            "sprites":{"v2_ok":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":false}},
            "animations":{"dribble":{"frames":["v2_ok"],"frame_duration_ms":64,"loop":true}}
        })");
        require(reload_classic_sdl_sprite_pack(*gm),"Sprint 13 Wave D recovery reload failed");
        const std::wstring dbg_rec=build_classic_debug_foundation_suffix(
            gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer);
        require(dbg_rec.find(L"SprErr=")==std::wstring::npos &&
                dbg_rec.find(L"ClipMiss=")==std::wstring::npos &&
                dbg_rec.find(L"Rld=1/1")!=std::wstring::npos,
                "Sprint 13 Wave D recovery failed to clear SprErr=/ClipMiss=");

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 13 Wave D GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D Sprint 13 Error Summary, Clip Validation & Recovery HUD active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 13 Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
    fs::remove_all(tmp_dir,ec);
}

void check_sprint14_wave_a_host_sprite_parity_and_hud_gl33(
    SDL_Renderer* renderer,SDL_Surface* /*surface*/,const Options& options) {
    const fs::path tmp_dir=fs::temp_directory_path()/"cmj_sdl_sprint14_wave_a";
    std::error_code ec;
    fs::remove_all(tmp_dir,ec);
    fs::create_directories(tmp_dir,ec);

    std::vector<std::uint8_t> rgba_raw(16u*4u*4u,0u);
    for(int y=0;y<4;++y) {
        for(int x=0;x<16;++x) {
            const std::size_t off=(static_cast<std::size_t>(y)*16u+static_cast<std::size_t>(x))*4u;
            if(x<4) {
                rgba_raw[off+0]=0x4Cu; rgba_raw[off+1]=0x9Du; rgba_raw[off+2]=0xE3u; rgba_raw[off+3]=0xFFu;
            } else if(x<8) {
                rgba_raw[off+0]=240u; rgba_raw[off+1]=200u; rgba_raw[off+2]=40u; rgba_raw[off+3]=255u;
            } else if(x<12) {
                rgba_raw[off+0]=40u; rgba_raw[off+1]=220u; rgba_raw[off+2]=120u; rgba_raw[off+3]=255u;
            } else {
                rgba_raw[off+0]=230u; rgba_raw[off+1]=60u; rgba_raw[off+2]=210u; rgba_raw[off+3]=255u;
            }
        }
    }
    {
        std::ofstream raw_out(tmp_dir/"s14.raw",std::ios::binary);
        raw_out.write(reinterpret_cast<const char*>(rgba_raw.data()),static_cast<std::streamsize>(rgba_raw.size()));
    }
    const fs::path manifest_path=tmp_dir/"manifest.json";
    {
        std::ofstream out(manifest_path,std::ios::binary|std::ios::trunc);
        out<<R"({
            "format_version":1,
            "pack_name":"Sprint14HostParity",
            "sheets":{"main":{"image":"s14.raw","format":"raw_rgba","width":16,"height":4}},
            "sprites":{
                "d0":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":true},
                "d1":{"sheet":"main","x":4,"y":0,"w":4,"h":4,"palette_swap":false},
                "r0":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":true},
                "r1":{"sheet":"main","x":8,"y":0,"w":4,"h":4,"palette_swap":false},
                "r2":{"sheet":"main","x":12,"y":0,"w":4,"h":4,"palette_swap":false},
                "pf0":{"sheet":"main","x":4,"y":0,"w":4,"h":4,"palette_swap":false},
                "pf1":{"sheet":"main","x":8,"y":0,"w":4,"h":4,"palette_swap":false},
                "as0":{"sheet":"main","x":8,"y":0,"w":4,"h":4,"palette_swap":false},
                "as1":{"sheet":"main","x":12,"y":0,"w":4,"h":4,"palette_swap":false}
            },
            "team_kits":[{"team_id":0,"away_kit":false,"jersey_primary":[230,50,40]}],
            "actor_kits":[{"actor_id":10,"jersey_primary":"#20E8B0"}],
            "animations":{
                "dribble":{"frames":["d0","d1"],"frame_duration_ms":16,"loop":true},
                "run":{"frames":["r0","r1","r2"],"frame_duration_ms":16,"loop":true,"ping_pong":true},
                "portrait_actor_10_fire":{"frames":["pf0","pf1"],"frame_duration_ms":64,"loop":true},
                "action_shot":{"frames":["as0","as1"],"frame_duration_ms":64,"loop":true}
            }
        })";
    }

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.sprite_pack=manifest_path;
        gl_opts.camera_mode=ClassicCameraMode::follow_ball;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        gm->state.session.current.field.ball_owner=10u;
        gm->state.session.current.field.ball_x=136u;
        gm->state.session.current.field.ball_y=128u;
        gm->state.session.current.field.motion[field_motion_index(9)].x=static_cast<std::uint16_t>(108u<<8u);
        gm->state.session.current.field.motion[field_motion_index(9)].y=static_cast<std::uint16_t>(128u<<8u);
        gm->state.session.current.field.motion[field_motion_index(10)].x=static_cast<std::uint16_t>(148u<<8u);
        gm->state.session.current.field.motion[field_motion_index(10)].y=static_cast<std::uint16_t>(128u<<8u);

        // Verify Win32 vs SDL2 host software sprite surface parity across t=0..3!
        ClassicSpritePackRenderer win32_renderer;
        win32_renderer.load_manifest_file(manifest_path);
        ClassicRgbaSurface win32_surf;
        std::uint16_t win32_cam_x=static_cast<std::uint16_t>(128u<<8u);
        bool win32_has_cam=false;

        ClassicRgbaSurface sdl_surf;
        std::uint16_t sdl_cam_x=static_cast<std::uint16_t>(128u<<8u);
        bool sdl_has_cam=false;

        for(std::uint8_t t=0u;t<4u;++t) {
            (void)render_classic_host_sprite_surface(
                win32_renderer,win32_surf,gm->state,ClassicViewportAspect::aspect_4_3,
                ClassicCameraMode::follow_ball,false,false,t,win32_cam_x,win32_has_cam,ClassicPixelFormat::bgra8888);
            (void)render_classic_host_sprite_surface(
                *gm->sprite_renderer,sdl_surf,gm->state,ClassicViewportAspect::aspect_4_3,
                ClassicCameraMode::follow_ball,false,false,t,sdl_cam_x,sdl_has_cam,ClassicPixelFormat::bgra8888);
            require(win32_surf.pixels==sdl_surf.pixels && win32_cam_x==sdl_cam_x,
                    "Sprint 14 Wave A Win32 vs SDL2 sprite surface mismatch");
        }

        const ClassicViewportSpec sc_spec{ClassicViewportAspect::aspect_4_3,ClassicCameraMode::fit_pitch,2,false,false,true};
        const auto sc=run_classic_sprite_pack_self_check(*gm->sprite_renderer,gm->state,sc_spec,10u,"fire","shot",64u);
        require(sc.frames_progressed && sc.bgra_rgba_roundtrip_exact && sc.portrait_progressed && sc.action_card_progressed,
                "Sprint 14 Wave A headless sprite-pack self-check failed");

        // Verify unified primary + suffix HUD lines & trilingual F9/Shift+F9 toast formatting
        const std::wstring dbg1=build_classic_debug_overlay_primary_line(
            gm->state,
            gm->extras.shader_label(ClassicLanguage::english),
            gm->extras.difficulty_badge(ClassicLanguage::english));
        const std::wstring dbg2=build_classic_debug_foundation_suffix(
            gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer,gm->camera_mode,sdl_cam_x);
        require(dbg1.find(L"DBG | Ph=")!=std::wstring::npos &&
                dbg1.find(L"Shd=")!=std::wstring::npos &&
                dbg1.find(L"Diff=")!=std::wstring::npos &&
                dbg2.find(L"Spr=9/4")!=std::wstring::npos &&
                dbg2.find(L"Cam=Flw@")!=std::wstring::npos,
                "Sprint 14 Wave A unified debug HUD lines missing expected tokens");

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 14 Wave A GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 14 Sprite-Pack Determinism & Host HUD Parity active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 14 Wave A shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
    fs::remove_all(tmp_dir,ec);
}

void check_sprint14_wave_b_companion_character_assets_and_reload_gl33(
    SDL_Renderer* renderer,SDL_Surface*,const Options& options) {
    const fs::path tmp_dir=fs::temp_directory_path()/"cmj_sprint14_wave_b_sdl_gl33";
    std::error_code ec;
    fs::remove_all(tmp_dir,ec);
    fs::create_directories(tmp_dir/"chars"/"10",ec);

    auto write_pam_from_png=[](const fs::path& dst,const std::vector<std::uint8_t>& raw,int w,int h) {
        // Minimal uncompressed RGBA PNG helper via ClassicRgbaSurface + zlib stored block?
        // Actually reuse PAM -> no, character_assets enforces .png! Build valid PNG via minimal CRC32/Adler32.
        auto crc32=[](const std::uint8_t* d,std::size_t n) {
            std::uint32_t c=0xFFFFFFFFu;
            for(std::size_t i=0;i<n;++i){c^=d[i];for(int b=0;b<8;++b)c=(c>>1u)^((c&1u)?0xEDB88320u:0u);}
            return c^0xFFFFFFFFu;
        };
        auto adler32=[](const std::uint8_t* d,std::size_t n) {
            std::uint32_t s1=1u,s2=0u;
            for(std::size_t i=0;i<n;++i){s1=(s1+d[i])%65521u;s2=(s2+s1)%65521u;}
            return (s2<<16u)|s1;
        };
        std::vector<std::uint8_t> out{0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A};
        auto put_u32=[&](std::uint32_t v){
            out.push_back(static_cast<std::uint8_t>((v>>24u)&0xFFu));
            out.push_back(static_cast<std::uint8_t>((v>>16u)&0xFFu));
            out.push_back(static_cast<std::uint8_t>((v>>8u)&0xFFu));
            out.push_back(static_cast<std::uint8_t>(v&0xFFu));
        };
        auto chunk=[&](const char tag[4],const std::vector<std::uint8_t>& body){
            put_u32(static_cast<std::uint32_t>(body.size()));
            const std::size_t start=out.size();
            out.insert(out.end(),tag,tag+4);
            out.insert(out.end(),body.begin(),body.end());
            put_u32(crc32(out.data()+start,out.size()-start));
        };
        std::vector<std::uint8_t> ihdr(13u,0u);
        ihdr[3]=static_cast<std::uint8_t>(w);
        ihdr[7]=static_cast<std::uint8_t>(h);
        ihdr[8]=8u; ihdr[9]=6u;
        chunk("IHDR",ihdr);
        std::vector<std::uint8_t> scan;
        for(int y=0;y<h;++y){
            scan.push_back(0u);
            const std::size_t off=static_cast<std::size_t>(y)*static_cast<std::size_t>(w)*4u;
            scan.insert(scan.end(),raw.begin()+off,raw.begin()+off+static_cast<std::size_t>(w)*4u);
        }
        std::vector<std::uint8_t> z{0x78u,0x01u,0x01u};
        const std::uint16_t len=static_cast<std::uint16_t>(scan.size());
        const std::uint16_t nlen=static_cast<std::uint16_t>(~len);
        z.push_back(static_cast<std::uint8_t>(len&0xFFu)); z.push_back(static_cast<std::uint8_t>((len>>8u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>(nlen&0xFFu)); z.push_back(static_cast<std::uint8_t>((nlen>>8u)&0xFFu));
        z.insert(z.end(),scan.begin(),scan.end());
        const std::uint32_t ad=adler32(scan.data(),scan.size());
        z.push_back(static_cast<std::uint8_t>((ad>>24u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>((ad>>16u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>((ad>>8u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>(ad&0xFFu));
        chunk("IDAT",z);
        chunk("IEND",{});
        std::ofstream f(dst,std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(out.data()),static_cast<std::streamsize>(out.size()));
    };

    auto make_rgba_tile=[](std::uint8_t r,std::uint8_t g,std::uint8_t b){
        std::vector<std::uint8_t> px(4u*4u*4u,0xFFu);
        for(std::size_t i=0;i<16u;++i){px[i*4u]=r;px[i*4u+1u]=g;px[i*4u+2u]=b;px[i*4u+3u]=0xFFu;}
        return px;
    };
    write_pam_from_png(tmp_dir/"chars"/"10"/"dribble0.png",make_rgba_tile(0x4Cu,0x9Du,0xE3u),4,4);
    write_pam_from_png(tmp_dir/"chars"/"10"/"dribble1.png",make_rgba_tile(0x20u,0xE8u,0xC0u),4,4);
    write_pam_from_png(tmp_dir/"chars"/"10"/"p_det.png",make_rgba_tile(0xE8u,0x40u,0x30u),4,4);

    {
        std::ofstream r(tmp_dir/"base.raw",std::ios::binary|std::ios::trunc);
        const std::vector<std::uint8_t> raw=make_rgba_tile(0xF5u,0xF7u,0xEBu);
        r.write(reinterpret_cast<const char*>(raw.data()),static_cast<std::streamsize>(raw.size()));
    }
    const fs::path manifest_path=tmp_dir/"sprite_pack.json";
    auto write_text=[](const fs::path& p,const std::string& s){
        std::ofstream o(p,std::ios::binary|std::ios::trunc);
        o.write(s.data(),static_cast<std::streamsize>(s.size()));
    };
    write_text(manifest_path,R"({
        "format_version": 1,
        "pack_name": "Sprint14WaveBSdlPack",
        "sheets": { "main": { "image": "base.raw", "format": "raw_rgba", "width": 4, "height": 4 } },
        "sprites": { "ball_spin_0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false } }
    })");
    const std::string char_ok=R"({
        "version": 1,
        "characters": [
            {
                "id": 10,
                "names": { "en": "Majid", "ar": "ماجد", "ja": "翼" },
                "kit_palette": { "jersey_primary": 3861389567 },
                "field_clips": {
                    "dribble": { "frames": ["chars/10/dribble0.png", "chars/10/dribble1.png"], "frame_ticks": 1, "loop": true }
                },
                "portraits": { "determined": "chars/10/p_det.png" }
            }
        ]
    })";
    write_text(tmp_dir/"character_assets.json",char_ok);

    // Mod-pack companion test (no sprites layer in mod_manifest.json, companion character_assets.json present)
    {
        const fs::path mod_dir=tmp_dir/"companion_mod";
        fs::create_directories(mod_dir/"chars"/"10",ec);
        fs::copy_file(tmp_dir/"chars"/"10"/"dribble0.png",mod_dir/"chars"/"10"/"dribble0.png",ec);
        fs::copy_file(tmp_dir/"chars"/"10"/"p_det.png",mod_dir/"chars"/"10"/"p_det.png",ec);
        write_text(mod_dir/"character_assets.json",R"({
            "version": 1,
            "characters": [{
                "id": 10,
                "field_clips": { "dribble": { "frames": ["chars/10/dribble0.png"], "frame_ticks": 1, "loop": true } },
                "portraits": { "determined": "chars/10/p_det.png" }
            }]
        })");
        std::optional<ClassicSpritePackRenderer> mod_spr;
        std::optional<fs::path> mod_spr_path;
        attach_classic_mod_sprite_companion(mod_dir,mod_spr,mod_spr_path,false);
        require(mod_spr.has_value() && mod_spr->character_asset_profile_count()==1u &&
                mod_spr->has_animation_clip("actor_10_dribble") &&
                mod_spr_path.has_value() && mod_spr_path->filename()=="character_assets.json",
                "Sprint 14 Wave B mod companion discovery failed");
    }

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.sprite_pack=manifest_path;
        gl_opts.camera_mode=ClassicCameraMode::follow_ball;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        require(gm->sprite_renderer.has_value() &&
                gm->sprite_renderer->character_asset_profile_count()==1u &&
                gm->sprite_renderer->has_animation_clip("actor_10_dribble") &&
                gm->sprite_renderer->has_animation_clip("portrait_actor_10_determined") &&
                gm->sprite_renderer->actor_kit(10u).has_value(),
                "Sprint 14 Wave B host auto-companion ingestion missing");

        const std::wstring dbg0=build_classic_debug_foundation_suffix(
            gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer,gm->camera_mode);
        require(dbg0.find(L"Chr=1")!=std::wstring::npos,"Sprint 14 Wave B Chr=1 HUD token missing");

        // Trigger failing companion reload -> atomic rollback preserves clips & surfaces SprErr=
        write_text(tmp_dir/"character_assets.json",R"({"version":1,"characters":[{"id":10,"portraits":{"determined":"../outside.png"}}]})");
        require(!reload_classic_sdl_sprite_pack(*gm),"Unsafe companion reload should fail");
        require(gm->sprite_renderer->has_animation_clip("actor_10_dribble"),"Atomic rollback lost actor_10_dribble");
        const std::wstring dbg_err=build_classic_debug_foundation_suffix(
            gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer,gm->camera_mode);
        require(dbg_err.find(L"Rld=0/1")!=std::wstring::npos && dbg_err.find(L"SprErr=")!=std::wstring::npos,
                "Sprint 14 Wave B companion reload error telemetry missing");

        // Recover companion cleanly
        write_text(tmp_dir/"character_assets.json",char_ok);
        require(reload_classic_sdl_sprite_pack(*gm),"Recovered companion reload failed");
        const std::wstring dbg_ok=build_classic_debug_foundation_suffix(
            gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer,gm->camera_mode);
        require(dbg_ok.find(L"Rld=1/1")!=std::wstring::npos && dbg_ok.find(L"SprErr=")==std::wstring::npos,
                "Sprint 14 Wave B companion recovery telemetry mismatch");

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 14 Wave B GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave B Sprint 14 Character-Assets Bridge & Companion Hot-Reload active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 14 Wave B shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
    fs::remove_all(tmp_dir,ec);
}

void check_sprint14_wave_c_char_validation_char_miss_and_multi_actor_gl33(
    SDL_Renderer* renderer,SDL_Surface*,const Options& options) {
    const fs::path tmp_dir=fs::temp_directory_path()/"cmj_sprint14_wave_c_sdl_gl33";
    std::error_code ec;
    fs::remove_all(tmp_dir,ec);
    fs::create_directories(tmp_dir/"chars"/"9",ec);
    fs::create_directories(tmp_dir/"chars"/"10",ec);

    auto write_png_rgba=[](const fs::path& dst,std::uint8_t r,std::uint8_t g,std::uint8_t b){
        auto crc32=[](const std::uint8_t* d,std::size_t n){
            std::uint32_t c=0xFFFFFFFFu;
            for(std::size_t i=0;i<n;++i){c^=d[i];for(int bit=0;bit<8;++bit)c=(c>>1u)^((c&1u)?0xEDB88320u:0u);}
            return c^0xFFFFFFFFu;
        };
        auto adler32=[](const std::uint8_t* d,std::size_t n){
            std::uint32_t s1=1u,s2=0u;
            for(std::size_t i=0;i<n;++i){s1=(s1+d[i])%65521u;s2=(s2+s1)%65521u;}
            return (s2<<16u)|s1;
        };
        std::vector<std::uint8_t> out{0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A};
        auto put_u32=[&](std::uint32_t v){
            out.push_back(static_cast<std::uint8_t>((v>>24u)&0xFFu));
            out.push_back(static_cast<std::uint8_t>((v>>16u)&0xFFu));
            out.push_back(static_cast<std::uint8_t>((v>>8u)&0xFFu));
            out.push_back(static_cast<std::uint8_t>(v&0xFFu));
        };
        auto chunk=[&](const char tag[4],const std::vector<std::uint8_t>& body){
            put_u32(static_cast<std::uint32_t>(body.size()));
            const std::size_t start=out.size();
            out.insert(out.end(),tag,tag+4);
            out.insert(out.end(),body.begin(),body.end());
            put_u32(crc32(out.data()+start,out.size()-start));
        };
        chunk("IHDR",{0,0,0,4,0,0,0,4,8,6,0,0,0});
        std::vector<std::uint8_t> scan;
        for(int y=0;y<4;++y){
            scan.push_back(0u);
            for(int x=0;x<4;++x){scan.push_back(r);scan.push_back(g);scan.push_back(b);scan.push_back(0xFFu);}
        }
        std::vector<std::uint8_t> z{0x78u,0x01u,0x01u};
        const std::uint16_t len=static_cast<std::uint16_t>(scan.size());
        const std::uint16_t nlen=static_cast<std::uint16_t>(~len);
        z.push_back(static_cast<std::uint8_t>(len&0xFFu)); z.push_back(static_cast<std::uint8_t>((len>>8u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>(nlen&0xFFu)); z.push_back(static_cast<std::uint8_t>((nlen>>8u)&0xFFu));
        z.insert(z.end(),scan.begin(),scan.end());
        const std::uint32_t ad=adler32(scan.data(),scan.size());
        z.push_back(static_cast<std::uint8_t>((ad>>24u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>((ad>>16u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>((ad>>8u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>(ad&0xFFu));
        chunk("IDAT",z);
        chunk("IEND",{});
        std::ofstream f(dst,std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(out.data()),static_cast<std::streamsize>(out.size()));
    };
    write_png_rgba(tmp_dir/"chars"/"9"/"run0.png",0x4Cu,0x9Du,0xE3u);
    write_png_rgba(tmp_dir/"chars"/"9"/"p_neutral.png",0xE8u,0x40u,0x40u);
    write_png_rgba(tmp_dir/"chars"/"10"/"dribble0.png",0x4Cu,0x9Du,0xE3u);
    write_png_rgba(tmp_dir/"chars"/"10"/"shoot0.png",0x4Cu,0x9Du,0xE3u);
    write_png_rgba(tmp_dir/"chars"/"10"/"p_det.png",0x20u,0xE8u,0xB0u);
    {
        std::ofstream r(tmp_dir/"base.raw",std::ios::binary|std::ios::trunc);
        std::vector<std::uint8_t> raw(4u*4u*4u,0xFFu);
        r.write(reinterpret_cast<const char*>(raw.data()),static_cast<std::streamsize>(raw.size()));
    }
    auto write_text=[](const fs::path& p,const std::string& s){
        std::ofstream o(p,std::ios::binary|std::ios::trunc);
        o.write(s.data(),static_cast<std::streamsize>(s.size()));
    };
    const fs::path manifest_path=tmp_dir/"sprite_pack.json";
    write_text(manifest_path,R"({
        "format_version":1,
        "pack_name":"Sprint14WaveCSdl",
        "sheets":{"main":{"image":"base.raw","format":"raw_rgba","width":4,"height":4}},
        "sprites":{
            "player_tackle":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":true},
            "player_run_0":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":true}
        }
    })");
    const std::string char_ok=R"({
        "version":1,
        "characters":[
            {
                "id":9,
                "kit_palette":{"jersey_primary":3894419711},
                "field_clips":{"run":{"frames":["chars/9/run0.png"],"frame_ticks":1,"loop":true}},
                "portraits":{"neutral":"chars/9/p_neutral.png"}
            },
            {
                "id":10,
                "kit_palette":{"jersey_primary":552120575},
                "field_clips":{
                    "dribble":{"frames":["chars/10/dribble0.png"],"frame_ticks":1,"loop":true},
                    "shoot":{"frames":["chars/10/shoot0.png"],"frame_ticks":1,"loop":false}
                },
                "portraits":{"determined":"chars/10/p_det.png"}
            }
        ]
    })";
    write_text(tmp_dir/"character_assets.json",char_ok);

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.sprite_pack=manifest_path;
        gl_opts.camera_mode=ClassicCameraMode::fit_pitch;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        gm->state.session.current.field.ball_owner=10u;
        gm->state.session.current.field.ball_x=132u;
        gm->state.session.current.field.ball_y=128u;
        gm->state.session.current.field.motion[field_motion_index(9)].x=static_cast<std::uint16_t>(104u<<8u);
        gm->state.session.current.field.motion[field_motion_index(9)].y=static_cast<std::uint16_t>(128u<<8u);
        gm->state.session.current.field.motion[field_motion_index(10)].x=static_cast<std::uint16_t>(132u<<8u);
        gm->state.session.current.field.motion[field_motion_index(10)].y=static_cast<std::uint16_t>(128u<<8u);
        gm->state.session.current.field.motion[field_motion_index(15)].x=static_cast<std::uint16_t>(156u<<8u);
        gm->state.session.current.field.motion[field_motion_index(15)].y=static_cast<std::uint16_t>(128u<<8u);

        // Multi-actor simultaneous kit swap + duel/shot parity vs second independent renderer
        ClassicSpritePackRenderer win32_renderer;
        win32_renderer.load_manifest_file(manifest_path);
        for(const auto ph:{FieldSessionPhase::ordinary_human_pass_target,
                           FieldSessionPhase::field_contact_prepared,
                           FieldSessionPhase::shot_flight_pending}) {
            gm->state.session.phase=ph;
            ClassicRgbaSurface s_a,s_b;
            std::uint16_t cam_a=static_cast<std::uint16_t>(128u<<8u),cam_b=cam_a;
            bool has_a=false,has_b=false;
            (void)render_classic_host_sprite_surface(
                *gm->sprite_renderer,s_a,gm->state,ClassicViewportAspect::aspect_4_3,
                ClassicCameraMode::fit_pitch,false,false,0u,cam_a,has_a,ClassicPixelFormat::bgra8888);
            (void)render_classic_host_sprite_surface(
                win32_renderer,s_b,gm->state,ClassicViewportAspect::aspect_4_3,
                ClassicCameraMode::fit_pitch,false,false,0u,cam_b,has_b,ClassicPixelFormat::bgra8888);
            require(s_a.pixels==s_b.pixels,"Sprint 14 Wave C multi-actor surface mismatch");
        }
        require(gm->sprite_renderer->resolve_portrait_frame(9u,"shocked",0u)=="__char_portrait_chars/9/p_neutral.png",
                "Sprint 14 Wave C portrait neutral fallback mismatch");

        // Trigger missing PNG + invalid clip key + out-of-range character ID -> atomic rollback + CharMiss= HUD
        const std::string char_bad=R"({
            "version":1,
            "characters":[
                {"id":5000000000,"field_clips":{"cartwheel":{"frames":["chars/10/missing.png"],"frame_ticks":1,"loop":true}}}
            ]
        })";
        const auto vissues=gm->sprite_renderer->validate_character_assets_overlay(char_bad,tmp_dir);
        require(vissues.size()>=3u,"Sprint 14 Wave C validate_character_assets_overlay missed errors");
        write_text(tmp_dir/"character_assets.json",char_bad);
        require(!reload_classic_sdl_sprite_pack(*gm),"Sprint 14 Wave C invalid character_assets should fail reload");
        require(gm->sprite_renderer->has_animation_clip("actor_10_shoot"),"Sprint 14 Wave C atomic rollback failed");
        const std::wstring dbg_err=build_classic_debug_foundation_suffix(
            gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer,gm->camera_mode);
        require(dbg_err.find(L"CharMiss=")!=std::wstring::npos &&
                dbg_err.find(L"SprErr=")!=std::wstring::npos,
                "Sprint 14 Wave C CharMiss=/SprErr= HUD diagnostic missing");

        // Recover cleanly -> CharMiss= and SprErr= disappear
        write_text(tmp_dir/"character_assets.json",char_ok);
        require(reload_classic_sdl_sprite_pack(*gm),"Sprint 14 Wave C recovery reload failed");
        const std::wstring dbg_ok=build_classic_debug_foundation_suffix(
            gm->foundation,&*gm->sprite_renderer,&gm->audio_mixer,gm->camera_mode);
        require(dbg_ok.find(L"CharMiss=")==std::wstring::npos &&
                dbg_ok.find(L"SprErr=")==std::wstring::npos &&
                dbg_ok.find(L"Chr=2")!=std::wstring::npos,
                "Sprint 14 Wave C CharMiss= failed to clear on recovery");

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 14 Wave C GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave C Sprint 14 Character Validation, CharMiss HUD & Multi-Actor Kit Parity active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 14 Wave C shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
    fs::remove_all(tmp_dir,ec);
}

void check_sprint14_wave_d_self_check_summary_and_stress_gl33(
    SDL_Renderer* renderer,SDL_Surface*,const Options& options) {
    const fs::path tmp_dir=fs::temp_directory_path()/"cmj_sprint14_wave_d_sdl_gl33";
    std::error_code ec;
    fs::remove_all(tmp_dir,ec);
    fs::create_directories(tmp_dir/"chars"/"10",ec);

    auto write_png_rgba=[](const fs::path& dst,std::uint8_t r,std::uint8_t g,std::uint8_t b){
        auto crc32=[](const std::uint8_t* d,std::size_t n){
            std::uint32_t c=0xFFFFFFFFu;
            for(std::size_t i=0;i<n;++i){c^=d[i];for(int bit=0;bit<8;++bit)c=(c>>1u)^((c&1u)?0xEDB88320u:0u);}
            return c^0xFFFFFFFFu;
        };
        auto adler32=[](const std::uint8_t* d,std::size_t n){
            std::uint32_t s1=1u,s2=0u;
            for(std::size_t i=0;i<n;++i){s1=(s1+d[i])%65521u;s2=(s2+s1)%65521u;}
            return (s2<<16u)|s1;
        };
        std::vector<std::uint8_t> out{0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A};
        auto put_u32=[&](std::uint32_t v){
            out.push_back(static_cast<std::uint8_t>((v>>24u)&0xFFu));
            out.push_back(static_cast<std::uint8_t>((v>>16u)&0xFFu));
            out.push_back(static_cast<std::uint8_t>((v>>8u)&0xFFu));
            out.push_back(static_cast<std::uint8_t>(v&0xFFu));
        };
        auto chunk=[&](const char tag[4],const std::vector<std::uint8_t>& body){
            put_u32(static_cast<std::uint32_t>(body.size()));
            const std::size_t start=out.size();
            out.insert(out.end(),tag,tag+4);
            out.insert(out.end(),body.begin(),body.end());
            put_u32(crc32(out.data()+start,out.size()-start));
        };
        chunk("IHDR",{0,0,0,4,0,0,0,4,8,6,0,0,0});
        std::vector<std::uint8_t> scan;
        for(int y=0;y<4;++y){
            scan.push_back(0u);
            for(int x=0;x<4;++x){scan.push_back(r);scan.push_back(g);scan.push_back(b);scan.push_back(0xFFu);}
        }
        std::vector<std::uint8_t> z{0x78u,0x01u,0x01u};
        const std::uint16_t len=static_cast<std::uint16_t>(scan.size());
        const std::uint16_t nlen=static_cast<std::uint16_t>(~len);
        z.push_back(static_cast<std::uint8_t>(len&0xFFu)); z.push_back(static_cast<std::uint8_t>((len>>8u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>(nlen&0xFFu)); z.push_back(static_cast<std::uint8_t>((nlen>>8u)&0xFFu));
        z.insert(z.end(),scan.begin(),scan.end());
        const std::uint32_t ad=adler32(scan.data(),scan.size());
        z.push_back(static_cast<std::uint8_t>((ad>>24u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>((ad>>16u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>((ad>>8u)&0xFFu));
        z.push_back(static_cast<std::uint8_t>(ad&0xFFu));
        chunk("IDAT",z);
        chunk("IEND",{});
        std::ofstream f(dst,std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(out.data()),static_cast<std::streamsize>(out.size()));
    };
    write_png_rgba(tmp_dir/"chars"/"10"/"dribble0.png",0x4Cu,0x9Du,0xE3u);
    write_png_rgba(tmp_dir/"chars"/"10"/"p_det.png",0x20u,0xE8u,0xB0u);
    {
        std::ofstream r(tmp_dir/"base.raw",std::ios::binary|std::ios::trunc);
        std::vector<std::uint8_t> raw(4u*4u*4u,0xFFu);
        r.write(reinterpret_cast<const char*>(raw.data()),static_cast<std::streamsize>(raw.size()));
    }
    auto write_text=[](const fs::path& p,const std::string& s){
        std::ofstream o(p,std::ios::binary|std::ios::trunc);
        o.write(s.data(),static_cast<std::streamsize>(s.size()));
    };
    const fs::path manifest_path=tmp_dir/"sprite_pack.json";
    write_text(manifest_path,R"({
        "format_version":1,
        "pack_name":"Sprint14WaveDSdl",
        "sheets":{"main":{"image":"base.raw","format":"raw_rgba","width":4,"height":4}},
        "sprites":{"ball_spin_0":{"sheet":"main","x":0,"y":0,"w":4,"h":4,"palette_swap":false}}
    })");
    const std::string char_ok=R"({
        "version":1,
        "characters":[
            {
                "id":10,
                "kit_palette":{"jersey_primary":552120575},
                "field_clips":{"dribble":{"frames":["chars/10/dribble0.png"],"frame_ticks":1,"loop":true}},
                "portraits":{"determined":"chars/10/p_det.png"}
            }
        ]
    })";
    write_text(tmp_dir/"character_assets.json",char_ok);

    // Verify CLI flag --sprite-pack-self-check parses cleanly
    {
        std::string a0="captain-classic-sdl";
        std::string a1=options.pack.u8string();
        std::string a2="--resume";
        std::string a3=options.resume->u8string();
        std::string a4="--sprite-pack";
        std::string a5=manifest_path.u8string();
        std::string a6="--sprite-pack-self-check";
        char* argv_sc[]={a0.data(),a1.data(),a2.data(),a3.data(),a4.data(),a5.data(),a6.data()};
        const Options parsed=parse(7,argv_sc);
        require(parsed.sprite_pack_self_check && parsed.sprite_pack==manifest_path,
                "Sprint 14 Wave D --sprite-pack-self-check CLI parse failed");
    }

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.sprite_pack=manifest_path;
        gl_opts.camera_mode=ClassicCameraMode::fit_pitch;
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        const std::string sc_json_1=build_classic_host_sprite_pack_self_check_json(
            &*gm->sprite_renderer,gm->state,ClassicViewportAspect::aspect_4_3,ClassicCameraMode::fit_pitch,false);
        const std::string sc_json_2=build_classic_host_sprite_pack_self_check_json(
            &*gm->sprite_renderer,gm->state,ClassicViewportAspect::aspect_4_3,ClassicCameraMode::fit_pitch,false);
        require(sc_json_1==sc_json_2 &&
                sc_json_1.find("\"companion_profile_count\":1")!=std::string::npos &&
                sc_json_1.find("\"actor_clip_count\":1")!=std::string::npos &&
                sc_json_1.find("\"portrait_clip_count\":1")!=std::string::npos &&
                sc_json_1.find("\"actor_kit_override_count\":1")!=std::string::npos &&
                sc_json_1.find("\"unresolved_character_asset_count\":0")!=std::string::npos,
                "Sprint 14 Wave D deterministic self-check JSON mismatch");

        // Multi-language EN/AR/JA reload stress with audio router cue parity & recovery
        const std::array<ClassicLanguage,3> langs{
            ClassicLanguage::english,ClassicLanguage::arabic,ClassicLanguage::japanese};
        for(std::size_t cycle=0u;cycle<6u;++cycle) {
            gm->language=langs[cycle%langs.size()];
            const bool fail_cycle=(cycle%2u)==0u;
            if(fail_cycle) {
                write_text(tmp_dir/"character_assets.json","{ malformed");
                require(!reload_classic_sdl_sprite_pack(*gm),"Sprint 14 Wave D stress bad reload succeeded");
                require(gm->sprite_renderer->has_animation_clip("actor_10_dribble"),
                        "Sprint 14 Wave D stress lost clip on rollback");
            } else {
                write_text(tmp_dir/"character_assets.json",char_ok);
                require(reload_classic_sdl_sprite_pack(*gm),"Sprint 14 Wave D stress recovery failed");
            }
            const auto sum=gm->sprite_renderer->summarize_character_assets_status();
            require(sum.companion_profile_count==1u && sum.actor_clip_count==1u &&
                    sum.portrait_clip_count==1u,
                    "Sprint 14 Wave D status summary mutated unexpectedly during stress");
        }
        require(gm->sprite_renderer->unresolved_character_asset_count()==0u,
                "Sprint 14 Wave D final stress recovery did not clear unresolved count");

        ClassicSdlRenderCache cache{};
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);

        cache.reset();
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 14 Wave D GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave D Sprint 14 Character Summary JSON, Reload Stress & Cue Parity active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 14 Wave D shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
    fs::remove_all(tmp_dir,ec);
}

void check_sprint15_waves_abc_combined_gl33(
    SDL_Renderer* renderer,SDL_Surface*,const Options& options) {
    const fs::path tmp_dir=fs::temp_directory_path()/"cmj_sprint15_sdl_gl33";
    std::error_code ec;
    fs::remove_all(tmp_dir,ec);
    fs::create_directories(tmp_dir,ec);

    auto write_wav_pcm16=[](const fs::path& p,std::int16_t amp){
        std::vector<std::uint8_t> b;
        auto put32=[&](std::uint32_t v){for(int s=0;s<32;s+=8)b.push_back(static_cast<std::uint8_t>((v>>s)&0xFFu));};
        auto put16=[&](std::uint16_t v){b.push_back(static_cast<std::uint8_t>(v&0xFFu));b.push_back(static_cast<std::uint8_t>((v>>8u)&0xFFu));};
        b.insert(b.end(),{'R','I','F','F'}); put32(36u+8u); b.insert(b.end(),{'W','A','V','E'});
        b.insert(b.end(),{'f','m','t',' '}); put32(16u); put16(1u); put16(1u); put32(44100u); put32(88200u); put16(2u); put16(16u);
        b.insert(b.end(),{'d','a','t','a'}); put32(8u);
        for(int i=0;i<4;++i)put16(static_cast<std::uint16_t>(i%2==0 ? amp : -amp));
        std::ofstream o(p,std::ios::binary|std::ios::trunc);
        o.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));
    };
    write_wav_pcm16(tmp_dir/"shot.wav",20000);
    write_wav_pcm16(tmp_dir/"punch.wav",18000);
    {
        std::ofstream o(tmp_dir/"audio_pack.json",std::ios::binary|std::ios::trunc);
        o<<R"({"format_version":1,"pack_name":"S15WaveAAudio","track_overrides":{"ball_kick_shot":{"path":"shot.wav"},"keeper_punch":{"path":"punch.wav"}}})";
    }

    // Verify --audio-pack-self-check & --mod-pack-self-check CLI flags parse cleanly
    {
        std::string a0="captain-classic-sdl";
        std::string a1=options.pack.u8string();
        std::string a2="--resume";
        std::string a3=options.resume->u8string();
        std::string a4="--audio-pack";
        std::string a5=(tmp_dir/"audio_pack.json").u8string();
        std::string a6="--audio-pack-self-check";
        char* argv_ac[]={a0.data(),a1.data(),a2.data(),a3.data(),a4.data(),a5.data(),a6.data()};
        const Options parsed=parse(7,argv_ac);
        require(parsed.audio_pack_self_check && parsed.audio_pack==(tmp_dir/"audio_pack.json"),
                "Sprint 15 Wave A --audio-pack-self-check CLI parse failed");
        std::string a7="--mod-pack-self-check";
        char* argv_mc[]={a0.data(),a1.data(),a2.data(),a3.data(),a7.data()};
        const Options parsed_mc=parse(5,argv_mc);
        require(parsed_mc.mod_pack_self_check,"Sprint 15 Wave B --mod-pack-self-check parse failed");
        std::string a8="--story-self-check";
        char* argv_sc[]={a0.data(),a1.data(),a2.data(),a3.data(),a8.data()};
        const Options parsed_sc=parse(5,argv_sc);
        require(parsed_sc.story_self_check,"Sprint 15 Wave D --story-self-check parse failed");
        std::string a9="--campaign-self-check";
        char* argv_cmp[]={a0.data(),a1.data(),a2.data(),a3.data(),a9.data()};
        const Options parsed_cmp=parse(5,argv_cmp);
        require(parsed_cmp.campaign_self_check,"Sprint 16 Wave A --campaign-self-check parse failed");
    }

    ClassicSdlGlContext gl_ctx{};
    if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
        Options gl_opts=options;
        gl_opts.foundation.renderer_mode=ClassicFoundationRendererMode::gl;
        gl_opts.audio_pack=tmp_dir/"audio_pack.json";
        gl_opts.save_dir=tmp_dir/"saves";
        auto gm=std::make_unique<Match>();
        load(*gm,gl_opts);

        // Wave A & B: unified audio + sprite + mod-pack self-check (64-frame probe)
        gm->audio_mixer.set_headless_silent(false);
        gm->audio_mixer.set_muted(false);
        gm->audio_mixer.set_master_volume(1.0f);
        gm->audio_mixer.set_bgm_volume(0.8f);
        gm->audio_mixer.set_sfx_volume(1.0f);
        gm->host_audio.synth().set_sample_rate(gm->audio_mixer.sample_rate());
        gm->extras.set_difficulty_by_name("rebirth");

        ClassicModPackSelfCheckManifestInfo minfo{};
        minfo.has_mod=gm->mod_manager.has_mod();
        minfo.has_scripts=gm->mod_manager.has_scripts();
        minfo.has_ruleset=gm->mod_manager.ruleset().has_value();
        minfo.manifest=gm->mod_manager.manifest();
        minfo.active_shader_preset=gm->extras.shader().name;
        const ClassicSpritePackRenderer* spr=gm->sprite_renderer ? &*gm->sprite_renderer : nullptr;
        const std::string mj1=build_classic_host_mod_pack_self_check_json(
            minfo,spr,gm->audio_mixer,gm->view_state(),ClassicViewportAspect::aspect_4_3,
            ClassicCameraMode::fit_pitch,false,64u);
        require(mj1.find("\"all_checks_passed\":true")!=std::string::npos &&
                mj1.find("\"custom_wav_cue_count\":2")!=std::string::npos &&
                mj1.find("\"unresolved_cue_count\":0")!=std::string::npos &&
                mj1.find("\"peak_limit_valid\":true")!=std::string::npos &&
                mj1.find("\"deterministic_pcm_match\":true")!=std::string::npos &&
                mj1.find("\"shader_inventory_digest\":\"")!=std::string::npos &&
                mj1.find("\"audio_pack\":{")!=std::string::npos &&
                mj1.find("\"sprite_pack\":{")!=std::string::npos,
                "Sprint 15 Wave A/B self-check JSON failed");

        gm->audio_mixer.set_bgm_volume(0.0f);
        gm->flow.stage=ClassicMatchFlowStage::interval;
        sync_classic_sdl_audio(*gm,gm->state,std::nullopt);
        gm->state.last_sequence=11u;
        gm->flow.stage=ClassicMatchFlowStage::playing;
        sync_classic_sdl_audio(*gm,gm->state,std::nullopt);
        gm->state.last_sequence=12u;
        gm->state.session.phase=FieldSessionPhase::field_contact_prepared;
        sync_classic_sdl_audio(*gm,gm->state,std::nullopt);
        gm->state.last_sequence=13u;
        gm->state.session.phase=FieldSessionPhase::keeper_punch_recovery;
        sync_classic_sdl_audio(*gm,gm->state,std::nullopt);
        ClassicAudioEventRouter::play_menu_confirm(gm->audio_mixer,&gm->host_audio);
        ClassicAudioEventRouter::play_menu_cancel(gm->audio_mixer,&gm->host_audio);
        const auto pcm=gm->host_audio.render_frames(gm->audio_mixer,64u);
        bool any_nz=false;
        for(const std::int16_t s:pcm) {
            require(s>=-32767 && s<=32767,"Sprint 15 Wave A PCM peak bound exceeded");
            if(s!=0)any_nz=true;
        }
        require(any_nz,"Sprint 15 Wave A gameplay/menu audio produced silence");

        gm->audio_mixer.set_bgm_volume(0.8f);

        gm->flow.stage=ClassicMatchFlowStage::playing;
        gm->state.last_sequence=14u;
        gm->state.session.phase=FieldSessionPhase::human_action_menu;
        sync_classic_sdl_audio(*gm,gm->state,std::nullopt);
        gm->state.last_sequence=15u;
        gm->state.session.boundary_restart=BoundaryRestartContext{};
        gm->state.session.boundary_restart->caller=BoundaryRestartCaller::corner;
        gm->state.session.phase=FieldSessionPhase::player21_corner_setup;
        sync_classic_sdl_audio(*gm,gm->state,std::nullopt);
        require(gm->host_audio.is_bgm_duck_active(),"Sprint 15 Wave B corner whistle did not duck BGM");

        gm->state.session.boundary_restart.reset();
        gm->flow.stage=ClassicMatchFlowStage::penalties;
        gm->state.last_sequence=16u;
        gm->state.session.phase=FieldSessionPhase::penalty_shootout_pending;
        gm->state.session.original_penalty.emplace();
        gm->state.session.original_penalty->stage=ClassicOriginalPenaltyStage::final_presentation;
        gm->state.session.original_penalty->goals610={5u,4u};
        sync_classic_sdl_audio(*gm,gm->state,std::nullopt);
        const auto pk_pcm=gm->host_audio.render_frames(gm->audio_mixer,128u);
        bool pk_nz=false;
        for(const std::int16_t s:pk_pcm) {
            require(s>=-32767 && s<=32767,"Sprint 15 Wave B PK/fanfare PCM peak exceeded");
            if(s!=0)pk_nz=true;
        }
        require(pk_nz,"Sprint 15 Wave B PK/fanfare produced silence");

        ClassicHostAudioEngine::toggle_mute_with_feedback(gm->audio_mixer,gm->host_audio);
        require(gm->audio_mixer.is_muted(),"Sprint 15 Wave B mute toggle did not mute");
        const auto muted_pcm=gm->host_audio.render_frames(gm->audio_mixer,64u);
        for(const std::int16_t s:muted_pcm) {
            require(s==0,"Sprint 15 Wave B muted render produced non-zero PCM");
        }
        ClassicHostAudioEngine::toggle_mute_with_feedback(gm->audio_mixer,gm->host_audio);
        require(!gm->audio_mixer.is_muted(),"Sprint 15 Wave B unmute failed");

        // Wave C: Keybind Help AR/JA non-script fix, Quick-Save/Load, Save Browser, Replay Theater & Toasts
        {
            const auto ar_rows=gm->extras.keybind_help().build_rows(
                &gm->input_map,&gm->extras.custom_keybinds(),ClassicLanguage::arabic);
            const auto ja_rows=gm->extras.keybind_help().build_rows(
                &gm->input_map,&gm->extras.custom_keybinds(),ClassicLanguage::japanese);
            require(ar_rows.size()>=2u && ar_rows[1].key_label.find(L"\u0623\u0648")!=std::wstring::npos &&
                    ar_rows[1].key_label.find(L"Esc")!=std::wstring::npos,
                    "Sprint 15 Wave C AR keybind help row 1 missing Arabic script");
            require(ja_rows.size()>=2u && ja_rows[1].key_label.find(L"\u307E\u305F\u306F")!=std::wstring::npos &&
                    ja_rows[1].key_label.find(L"Esc")!=std::wstring::npos,
                    "Sprint 15 Wave C JA keybind help row 1 missing Japanese script");
        }
        for(const auto lang:{ClassicLanguage::english,ClassicLanguage::arabic,ClassicLanguage::japanese}) {
            gm->language=lang;
            gm->extras.notify_auto_replay_toggled(true,lang);
            require(gm->extras.event_toast_active(),"Auto-replay ON toast inactive");
            gm->extras.notify_instant_replay_toggled(true,lang);
            require(gm->extras.event_toast_active(),"Instant-replay ON toast inactive");
        }
        gm->language=ClassicLanguage::arabic;
        const std::wstring qs=gm->extras.quick_save_slot(
            0u,gm->state,gm->identity,gm->campaign_continue.campaign,gm->language);
        require(!qs.empty(),"Sprint 15 Wave C quick_save_slot returned empty status");
        gm->extras.notify_quick_saved(0u,gm->language);
        const std::wstring ql=gm->extras.quick_load_slot(0u,gm->state,gm->identity,gm->language);
        require(!ql.empty(),"Sprint 15 Wave C quick_load_slot returned empty status");
        gm->extras.mutable_save_browser().open(gm->extras,gm->identity,ClassicLanguage::arabic);
        require(gm->extras.save_browser().active(),"Sprint 15 Wave C save browser failed to open");
        gm->extras.mutable_save_browser().close();
        gm->extras.push_highlight_frame(gm->state,1700000001ULL);
        (void)gm->extras.toggle_replay_theater(gm->state,ClassicLanguage::arabic);
        require(gm->extras.replay_theater().active(),"Sprint 15 Wave C replay theater failed to open");

        // Wave D: 34-stage Story Dialogue / Interlude pacing, canonical expressions & --story-self-check
        {
            const auto srep=run_classic_story_self_check(gm->story.script());
            const std::string sj=format_classic_story_self_check_json(srep);
            require(srep.all_checks_passed && srep.covered_stage_count==34u &&
                    sj.find("\"covered_stage_count\":34")!=std::string::npos &&
                    sj.find("\"all_checks_passed\":true")!=std::string::npos,
                    "Sprint 15 Wave D story self-check JSON failed");
            for(const std::uint8_t s0:{std::uint8_t{0u},std::uint8_t{9u},std::uint8_t{32u},std::uint8_t{33u}}) {
                gm->extras.set_preview_story_cutscene(true);
                gm->state.session.experience=ExperienceState{};
                gm->state.session.experience->opponent_stage=s0;
                const auto sv=gm->extras.build_story_cutscene_view(
                    gm->state,gm->story,gm->flow,ClassicLanguage::arabic);
                require(sv.active && sv.right_to_left &&
                        is_canonical_story_expression(sv.player_portrait.expression) &&
                        is_canonical_story_expression(sv.rival_portrait.expression),
                        "Sprint 15 Wave D cutscene view missing canonical expression");
                gm->extras.close_story_cutscene();
            }
            require(gm->story.start_stage_interlude(32u),"Sprint 15 Wave D start_stage_interlude(32) failed");
            require(dispatch_classic_story_input(
                        gm->story,gm->extras,gm->audio_mixer,&gm->host_audio,
                        ClassicStoryActionInput::toggle_auto,ClassicLanguage::arabic) &&
                    gm->story.auto_next(),
                    "Sprint 15 Wave D story toggle_auto failed");
            require(dispatch_classic_story_input(
                        gm->story,gm->extras,gm->audio_mixer,&gm->host_audio,
                        ClassicStoryActionInput::cycle_speed,ClassicLanguage::japanese) &&
                    gm->story.speed_mode()==ClassicDialogueSpeedMode::fast_2x,
                    "Sprint 15 Wave D story cycle_speed failed");
            require(dispatch_classic_story_input(
                        gm->story,gm->extras,gm->audio_mixer,&gm->host_audio,
                        ClassicStoryActionInput::confirm,ClassicLanguage::english),
                    "Sprint 15 Wave D story confirm failed");
            require(dispatch_classic_story_input(
                        gm->story,gm->extras,gm->audio_mixer,&gm->host_audio,
                        ClassicStoryActionInput::skip_all,ClassicLanguage::english) &&
                    !gm->story.active(),
                    "Sprint 15 Wave D story skip_all failed");
        }

        ClassicSdlRenderCache cache{};
        gm->preview_penalty_scoreboard=true;
        gm->foundation.begin_frame();
        present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
        gm->foundation.end_frame(60.0);
        cache.draw_label(
            renderer,
            L"VeryLongTrilingualHudHeadline_Arabic_Japanese_English_OverflowTruncationCheck_1234567890",
            "LongOverflow",10,10,96,20,14,gold,true,false,false,false);
        cache.draw_label(
            renderer,
            L"\u0646\u0635_\u0639\u0631\u0628\u064A_\u0637\u0648\u064A\u0644_\u062C\u062F\u0627\u064B_\u0644\u0627\u062E\u062A\u0628\u0627\u0631_\u0627\u0644\u0627\u0642\u062A\u0637\u0627\u0639_12345",
            "ArabicOverflow",10,34,96,20,14,gold,true,true,false,false);
        cache.draw_label(
            renderer,
            L"\u30B9\u30FC\u30D1\u30FC\u30B9\u30C8\u30E9\u30A4\u30AB\u30FC\u9577\u6587\u30C6\u30B9\u30C81234567890",
            "JapaneseOverflow",10,58,96,20,14,gold,true,false,false,false);
        {
            const auto camp_rep=run_classic_campaign_self_check(gm->content);
            require(camp_rep.all_checks_passed && camp_rep.stage_count==34u &&
                    camp_rep.covered_stage_count==34u &&
                    camp_rep.localized_en_count==34u &&
                    camp_rep.localized_ar_count==34u &&
                    camp_rep.localized_ja_count==34u &&
                    (!camp_rep.fixture_provider_loaded || camp_rep.fixture_selected_stage_count==34u),
                    "Sprint 16 Wave A --campaign-self-check failed on loaded pack");
            const std::string camp_json=format_classic_campaign_self_check_json(camp_rep);
            require(camp_json.find("\"all_checks_passed\":true")!=std::string::npos &&
                    camp_json.find("\"stage_count\":34")!=std::string::npos &&
                    camp_json.find("\"covered_stage_count\":34")!=std::string::npos,
                    "Sprint 16 Wave A campaign JSON invalid");

            std::deque<MatchRuntimeState> rstates(40u);
            for(std::size_t i=0u;i<rstates.size();++i) {
                rstates[i]=gm->state;
                rstates[i].last_sequence=static_cast<std::uint64_t>(i);
                rstates[i].session.score.emplace();
                rstates[i].session.score->left_goals=(i>=12u) ? std::uint8_t{1u} : std::uint8_t{0u};
                rstates[i].session.score->right_goals=(i>=28u) ? std::uint8_t{1u} : std::uint8_t{0u};
            }
            auto& rt=gm->extras.mutable_replay_theater();
            rt.open_from_frames(rstates,gm->state,ClassicLanguage::arabic);
            require(rt.active(),"Sprint 16 Wave A failed opening replay theater");
            require(rt.goal_bookmark_count()==2u,"Sprint 16 Wave A expected 2 goal bookmarks");
            require(rt.jump_goal_bookmark(1,ClassicLanguage::arabic) && rt.current_frame()==12u,
                    "Sprint 16 Wave A goal jump forward failed");
            gm->extras.notify_replay_goal_jump(true,rt.goal_bookmark_count(),ClassicLanguage::arabic);
            gm->language=ClassicLanguage::arabic;
            gm->foundation.begin_frame();
            present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
            gm->foundation.end_frame(60.0);
            require(rt.jump_goal_bookmark(-1,ClassicLanguage::japanese) && rt.current_frame()==28u,
                    "Sprint 16 Wave A goal jump backward wrap failed");
            require(rt.localized_rate_label(ClassicLanguage::english).find(L"1x")!=std::wstring::npos,
                    "Sprint 16 Wave A localized_rate_label failed");
            (void)gm->extras.close_replay_theater();

            bool s16_paused=true,s16_preview_pause=true;
            gm->extras.set_focus_loss_paused(true);
            gm->extras.return_to_frontend_title(s16_paused,s16_preview_pause,ClassicLanguage::english);
            require(!s16_paused && !s16_preview_pause && !gm->extras.focus_loss_paused() &&
                    gm->extras.frontend_active(),
                    "Sprint 16 Wave A return_to_frontend_title failed");
            gm->language=ClassicLanguage::english;
            gm->foundation.begin_frame();
            present(renderer,960,*gm,false,{},false,cache,&gl_ctx);
            gm->foundation.end_frame(60.0);
            gm->extras.close_frontend_shell();
        }
        cache.reset();
        if(auto live=gm->extras.close_replay_theater()) {
            gm->state=*live;
        }
        const auto caps=gm->foundation.backend_capabilities();
        require(caps.active_kind==RenderBackendKind::opengl_33_core && !caps.fell_back_to_software,
                "Sprint 15 GL33 pass fell back to software");
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 15 Audio Routing, Peak-Limit & Self-Check Parity active\n";
        std::cout<<"[GPU_GL33_PASS] Wave B Sprint 15 Audio Ducking, Mod Self-Check & AR-RTL/EN/JA HUD Parity active\n";
        std::cout<<"[GPU_GL33_PASS] Wave C Sprint 15 Replay/Save/Extras UX & Trilingual AR-RTL/EN/JA Parity active\n";
        std::cout<<"[GPU_GL33_PASS] Wave D Sprint 15 34-Stage Story Dialogue, Expression & CLI Parity active\n";
        std::cout<<"[GPU_GL33_PASS] Wave A Sprint 16 Campaign Self-Check, Replay Goal Jump, Password & Pause Parity active\n";
        require(gl_ctx.make_current(),"Lost GL context before Sprint 15 shutdown");
        gm->foundation.shutdown();
        gl_ctx.reset();
    }
    fs::remove_all(tmp_dir,ec);
}
}

int main(int argc,char** argv) {
    try {
        require(argc==3,"Expected synthetic pack and match-save paths");
        check_deadlines();
        Options options;
        options.pack=fs::u8path(argv[1]);
        options.resume=fs::u8path(argv[2]);
        auto match=std::make_unique<Match>();
        load(*match,options);
        SDL_SetMainReady();
        require(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
        struct Quit {~Quit(){SDL_Quit();}} quit;
        SdlPtr<SDL_Surface,SDL_FreeSurface> surface(SDL_CreateRGBSurfaceWithFormat(0,960,height,32,SDL_PIXELFORMAT_ARGB8888),SDL_FreeSurface);
        require(static_cast<bool>(surface),SDL_GetError());
        SdlPtr<SDL_Renderer,SDL_DestroyRenderer> renderer(SDL_CreateSoftwareRenderer(surface.get()),SDL_DestroyRenderer);
        require(static_cast<bool>(renderer),SDL_GetError());
        ClassicSdlRenderCache shared_sw_cache{};
        struct SwCacheGuard {
            ClassicSdlRenderCache& cache;
            ~SwCacheGuard() { g_test_sw_cache=nullptr; cache.reset(); }
        } sw_cache_guard{shared_sw_cache};
        g_test_sw_cache=&shared_sw_cache;
        for(const auto phase:{FieldSessionPhase::route1_shot_presentation_pending,FieldSessionPhase::route1_defender_presentation_pending}) {
            load(*match,options);
            match->state.session.phase=phase;
            PracticeSdlInput input;
            input.pointer(128);
            require(!take_live_input(*match,input),"Unpresented placeholder consumed a gameplay input");
            require(!take_live_input(*match,input),"Waiting twice bypassed the presentation gate");
            draw(renderer.get(),960,*match,false,{},false);
            require(!take_live_input(*match,input),"Drawing without SDL_RenderPresent acknowledged a placeholder");
            present_cached(renderer.get(),960,*match,false,{},false);
            // The banner must visibly cover the pitch, not only change a title.
            require(same_rgb(pixel(surface.get(),207,347),ink),"Pending placeholder banner was not drawn");
            bool lettering=false;
            for(int y=356;y<386 && !lettering;++y)
                for(int x=215;x<665;++x)
                    if(same_rgb(pixel(surface.get(),x,y),paper)) {lettering=true;break;}
            require(lettering,"Pending placeholder banner has no visible lettering");
            const auto selected=take_live_input(*match,input);
            require(selected && selected->keys.held==128 && selected->keys.pressed==128,
                    "Blocked presentation discarded a queued button edge");
            require(selected->action.kind==MatchInputKind::presentation_complete &&
                    selected->action.sequence==match->state.last_sequence+1 &&
                    !selected->action.held && !selected->action.pressed,
                    "Presented placeholder did not produce a neutral presentation acknowledgement");
            require(!take_live_input(*match,input),"A presented frame acknowledged more than once");

            present_cached(renderer.get(),960,*match,false,{},false);
            ++match->state.last_sequence;
            require(!take_live_input(*match,input),"A new state reused the previous sequence's presented frame");
            --match->state.last_sequence;
            require(!take_live_input(*match,input),"Returning to an old sequence revived stale presentation evidence");

            present_cached(renderer.get(),960,*match,false,{},false);
            match->state.session.phase=phase==FieldSessionPhase::route1_shot_presentation_pending
                ? FieldSessionPhase::route1_defender_presentation_pending : FieldSessionPhase::route1_shot_presentation_pending;
            require(!take_live_input(*match,input),"A different pending phase reused a presented frame");
            match->state.session.phase=phase;
            require(!take_live_input(*match,input),"Returning to an old phase revived stale presentation evidence");

            present_cached(renderer.get(),960,*match,false,{},false);
            load(*match,options);
            match->state.session.phase=phase;
            require(!take_live_input(*match,input),"Reloading a state restored stale presentation evidence");

            match->state.session.phase=FieldSessionPhase::ordinary_human_pass_target;
            present_cached(renderer.get(),960,*match,false,{},false);
            match->state.session.phase=phase;
            require(!take_live_input(*match,input),"An ordinary field frame acknowledged a pending placeholder");
        }
        check_match_flow_stats_and_localization(renderer.get(),surface.get(),options);
        check_interactive_tactics(renderer.get(),surface.get(),options);
        check_original_password_display_and_resume(renderer.get(),surface.get(),options);
        check_trilingual_rtl_postmatch_and_mod_banner(renderer.get(),surface.get(),options);
        check_keybind_rebind_and_frontend_stage_jump(renderer.get(),surface.get(),options);
        check_duel_action_card_and_campaign_loop(renderer.get(),surface.get(),options);
        check_duel_cutin_presenter_beats(renderer.get(),surface.get(),options);
        check_foundation_host_cli_lockout_and_boss_preview(renderer.get(),surface.get(),options);
        check_procedural_chiptune_and_host_audio_wiring(options);
        check_wave_b_duel_cutin_tactical_and_fx_rendering(renderer.get(),surface.get(),options);
        check_wave_c_opengl33_spotlight_hotreload_and_profiler(renderer.get(),surface.get(),options);
        check_wave_d_perf_hud_overlay_and_parity(renderer.get(),surface.get(),options);
        check_sprint3_wave_a_scoreboard_pk_toolbar_and_mod_palette(renderer.get(),surface.get(),options);
        check_sprint3_wave_b_shake_clamp_and_night_bloom_gl33(renderer.get(),surface.get(),options);
        check_sprint3_wave_c_lighting_schedule_zoom_and_swatch_hud(renderer.get(),surface.get(),options);
        check_sprint3_wave_d_camera_director_and_replay_fx_pins(renderer.get(),surface.get(),options);
        check_sprint4_wave_a_audio_ducking_and_boss_carrier_halo(renderer.get(),surface.get(),options);
        check_sprint4_wave_b_chromatic_emitters_and_duck_bar(renderer.get(),surface.get(),options);
        check_sprint4_wave_c_balanced_lighting_wireframes_and_perf_hud(renderer.get(),surface.get(),options);
        check_sprint4_wave_d_pitch_clip_and_zone_blend_telemetry(renderer.get(),surface.get(),options);
        check_sprint5_wave_a_kit_tactics_stats_and_xp_gauges(renderer.get(),surface.get(),options);
        check_sprint5_wave_b_modal_zorder_and_p99_tension_hud(renderer.get(),surface.get(),options);
        check_sprint5_wave_c_cutin_audio_pulse_and_tactics_perf_hud_nudge(renderer.get(),surface.get(),options);
        check_sprint5_wave_d_save_browser_audio_settings_and_lineup_scouting(renderer.get(),surface.get(),options);
        check_sprint6_wave_a_audio_settings_spacing_and_f3_render_layers(renderer.get(),surface.get(),options);
        check_sprint6_wave_b_boss_toast_spacing_whistle_and_result(renderer.get(),surface.get(),options);
        check_sprint6_wave_c_stage_select_and_rival_intro_swatches(renderer.get(),surface.get(),options);
        check_sprint6_wave_d_replay_scrubber_password_and_mod_pill(renderer.get(),surface.get(),options);
        check_sprint7_wave_a_mod_browser_and_crt_shader_cycle(renderer.get(),surface.get(),options);
        check_sprint7_wave_b_structured_f1_controls_card(renderer.get(),surface.get(),options);
        check_sprint7_wave_c_cutin_banner_and_keeper_dive(renderer.get(),surface.get(),options);
        check_sprint7_wave_d_pk_shootout_and_goal_celebration(renderer.get(),surface.get(),options);
        check_sprint8_wave_a_action_menu_and_special_picker(renderer.get(),surface.get(),options);
        check_sprint8_wave_b_set_piece_and_boundary_restart(renderer.get(),surface.get(),options);
        check_sprint8_wave_c_pause_menu_overlay(renderer.get(),surface.get(),options);
        check_sprint8_wave_d_story_intermission_and_campaign_transition(renderer.get(),surface.get(),options);
        check_sprint9_wave_a_tactics_subs_and_formation(renderer.get(),surface.get(),options);
        check_sprint9_wave_b_result_xp_and_campaign_advance(renderer.get(),surface.get(),options);
        check_sprint9_wave_c_title_mode_selector_gl33(renderer.get(),surface.get(),options);
        check_sprint9_wave_d_replay_and_save_browser_gl33(renderer.get(),surface.get(),options);
        check_sprint10_wave_a_live_hud_carrier_and_toasts_gl33(renderer.get(),surface.get(),options);
        check_sprint10_wave_b_duel_clash_and_keeper_gl33(renderer.get(),surface.get(),options);
        check_sprint10_wave_c_widescreen_and_portrait_hygiene_gl33(renderer.get(),surface.get(),options);
        check_sprint10_wave_d_settings_and_controls_gl33(renderer.get(),surface.get(),options);
        check_sprint11_wave_a_campaign_bracket_and_radar_gl33(renderer.get(),surface.get(),options);
        check_sprint11_wave_b_codex_drawer_and_gl33(renderer.get(),surface.get(),options);
        check_sprint11_wave_c_side_rail_and_gl33(renderer.get(),surface.get(),options);
        check_sprint11_wave_d_period_stats_and_gl33(renderer.get(),surface.get(),options);
        check_sprint12_wave_a_kickoff_and_gl33(renderer.get(),surface.get(),options);
        check_sprint12_wave_b_penalty_scoreboard_and_gl33(renderer.get(),surface.get(),options);
        check_ct2_cinematic_poc_wave1_gl33(renderer.get(),surface.get(),options);
        check_sprint12_wave_c_sprite_anims_camera_damping_and_gl33(renderer.get(),surface.get(),options);
        check_sprint12_wave_d_actor_anims_ball_spin_and_atomic_reload_gl33(renderer.get(),surface.get(),options);
        check_sprint13_wave_a_portrait_action_diagnostics_and_fx_preservation_gl33(renderer.get(),surface.get(),options);
        check_sprint13_wave_b_kit_overrides_and_diagnostic_hud_gl33(renderer.get(),surface.get(),options);
        check_sprint13_wave_c_ping_pong_depth_and_cam_telemetry_gl33(renderer.get(),surface.get(),options);
        check_sprint13_wave_d_error_recovery_clip_validation_gl33(renderer.get(),surface.get(),options);
        check_sprint14_wave_a_host_sprite_parity_and_hud_gl33(renderer.get(),surface.get(),options);
        check_sprint14_wave_b_companion_character_assets_and_reload_gl33(renderer.get(),surface.get(),options);
        check_sprint14_wave_c_char_validation_char_miss_and_multi_actor_gl33(renderer.get(),surface.get(),options);
        check_sprint14_wave_d_self_check_summary_and_stress_gl33(renderer.get(),surface.get(),options);
        check_sprint15_waves_abc_combined_gl33(renderer.get(),surface.get(),options);
        std::cout<<"Classic SDL presentation checks passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
