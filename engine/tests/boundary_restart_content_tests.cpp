#include "captain/boundary_restart_content.hpp"
#include <iostream>
#include <functional>
#include <stdexcept>
#include <string>

int main() try {
    unsigned failures=0;
    const auto test=[&](const char* name,const std::function<void()>& run) {
        try {run();}
        catch(const std::exception& error) {++failures;std::cerr<<"FAIL "<<name<<": "<<error.what()<<'\n';}
    };
    const auto require=[](bool value,const char* message) {
        if(!value)throw std::runtime_error(message);
    };
    const auto rejects=[&](const std::function<void()>& run) {
        try {run();}catch(const std::invalid_argument&) {return;}
        throw std::runtime_error("Invalid original state/content was accepted");
    };
    captain::BoundaryRestartContent c{};
    c.throw_in_takers={1,2,3,4};
    for(unsigned i=0;i<10;++i)c.taker_navigation[i].fill(static_cast<std::uint8_t>(i+1));
    c.corner_team_flags=0x20;c.corner_action_row=2;c.corner_recipient_row=3;
    c.corner_action_choices.fill(0x22);
    captain::validate_boundary_restart_content(c);
    if(captain::select_boundary_throw_in_taker(0,100,76,c)!=1 ||
       captain::select_boundary_throw_in_taker(11,100,76,c)!=15)
        throw std::runtime_error("Original side/orientation throw-in taker lookup is missing");
    test("throw held directions and horizontal priority",[&] {
        auto value=captain::move_boundary_throw_target(72,0,0,false,1);
        require(value.cell==84 && value.horizontal_offset==12 && value.depth==0 && value.scan_candidates,
            "Held right must update physical offset/target and request a candidate scan");
        value=captain::move_boundary_throw_target(72,0,2,false,15);
        require(value.cell==86 && value.horizontal_offset==12 && value.depth==2 && value.scan_candidates,
            "Horizontal/right must win over simultaneous other directions");
    });
    test("throw clamp still scans",[&] {
        for(const auto raw:{std::uint8_t(48),std::uint8_t(208)}) {
            const auto value=captain::move_boundary_throw_target(72,raw,0,false,raw==48?1:2);
            require(value.horizontal_offset==raw && value.cell==(raw==48?120:24) && value.scan_candidates,
                "The signed distance cap must retain the offset but still execute D8F7");
        }
        const auto left=captain::move_boundary_throw_target(0,0,0,false,2);
        const auto right=captain::move_boundary_throw_target(228,0,0,false,1);
        require(left.cell==0 && left.horizontal_offset==0 && left.scan_candidates &&
                right.cell==228 && right.horizontal_offset==0 && right.scan_candidates,
            "Pitch-edge clamping must retain coordinates and request the real scan");
    });
    test("throw top/bottom depth and no-direction preservation",[&] {
        auto value=captain::move_boundary_throw_target(72,0,4,false,4);
        require(value.cell==76 && value.depth==4 && value.scan_candidates,"Top depth must cap at four");
        value=captain::move_boundary_throw_target(72,0,0,false,8);
        require(value.cell==72 && value.depth==0 && value.scan_candidates,"Top depth must cap at zero");
        value=captain::move_boundary_throw_target(83,0,0,true,8);
        require(value.cell==82 && value.depth==1 && value.scan_candidates,"Bottom up must increase inward depth");
        value=captain::move_boundary_throw_target(83,0,4,true,12);
        require(value.cell==80 && value.depth==3 && value.scan_candidates,"Bottom down must win and decrease depth");
        value=captain::move_boundary_throw_target(83,244,3,true,128);
        require(value.cell==68 && value.horizontal_offset==244 && value.depth==3 && !value.scan_candidates,
            "A alone must retain coherent target state without inventing a candidate scan");
    });
    test("throw malformed physical context rejects",[&] {
        for(const auto invalid:{std::array<unsigned,4>{240,0,0,0}, {73,0,0,0}, {72,0,0,1},
                                {72,1,0,0}, {72,60,0,0}, {72,0,5,0}, {0,244,0,0}})
            rejects([&] {captain::move_boundary_throw_target(static_cast<std::uint8_t>(invalid[0]),
                static_cast<std::uint8_t>(invalid[1]),static_cast<std::uint8_t>(invalid[2]),bool(invalid[3]),1);});
    });
    test("corner direct recipient and selected row slot",[&] {
        std::array<std::uint8_t,8> row{};row.fill(19);row[1]=33;
        require(captain::select_boundary_corner_recipient(row,20,0,0)==14,
            "The two low recipient bits must not affect direct decoding");
        require(captain::select_boundary_corner_recipient(row,20,9,255)==18,
            "The current E2 low three bits must select the owning row entry");
        row.fill(40);
        require(captain::select_boundary_corner_recipient(row,20,0,0)==21,"Direct equality must skip by one");
        row.fill(44);
        require(captain::select_boundary_corner_recipient(row,21,0,0)==12,"Direct equality must wrap to twelve");
    });
    test("corner random recipient keeps original incoming carry",[&] {
        std::array<std::uint8_t,8> row{};row.fill(63);
        require(captain::select_boundary_corner_recipient(row,12,0,15)==14,
            "Encoded15 equality must add two from the original CMP carry");
        require(captain::select_boundary_corner_recipient(row,20,8,15)==12,
            "Encoded15 owner20 equality must add two and wrap, unlike direct decoding");
        require(captain::select_boundary_corner_recipient(row,21,9,15)==12,"Random equality wrap must handle twenty-one");
        require(captain::select_boundary_corner_recipient(row,20,14,15)==16,"Random low nibble must reduce modulo ten");
        require(captain::select_boundary_corner_recipient(row,20,255,255)==17,"Byte overflow must retain low-nibble arithmetic");
    });
    test("corner unsupported recipient dependencies reject",[&] {
        std::array<std::uint8_t,8> row{};row.fill(8);
        rejects([&] {captain::select_boundary_corner_recipient(row,11,0,0);});
        rejects([&] {captain::select_boundary_corner_recipient(row,22,0,0);});
        for(const auto invalid:{0u,1u,12u,13u,14u}) {
            row[0]=static_cast<std::uint8_t>(invalid<<2);
            rejects([&] {captain::select_boundary_corner_recipient(row,20,0,0);});
        }
        row.fill(8);row[7]=0;
        require(captain::select_boundary_corner_recipient(row,20,0,0)==12,
            "Unconsumed row entries must not replace the selected current dependency");
    });
    test("unsupported corner providers reject",[&] {
        auto valid=c;valid.corner_action_row=31;valid.corner_recipient_row=47;
        captain::validate_boundary_restart_content(valid);
        auto invalid=valid;invalid.corner_action_row=32;
        rejects([&] {captain::validate_boundary_restart_content(invalid);});
        invalid=valid;invalid.corner_recipient_row=48;
        rejects([&] {captain::validate_boundary_restart_content(invalid);});
        invalid=valid;invalid.corner_action_choices[0]=0x02;
        rejects([&] {captain::validate_boundary_restart_content(invalid);});
        invalid=valid;invalid.corner_action_choices[0]=0x92;
        rejects([&] {captain::validate_boundary_restart_content(invalid);});
        invalid=valid;invalid.corner_team_flags|=2;
        rejects([&] {captain::validate_boundary_restart_content(invalid);});
        // Original 28:$852E..$8538: bit 0 shifts corner formation 6->8 and 7->9; 28:$8571 accepts actions 1..8.
        auto extended=valid;extended.corner_team_flags|=1;extended.corner_action_choices[0]=0x43;
        captain::validate_boundary_restart_content(extended);
        const auto ext6=captain::choose_boundary_corner(6,0,extended);
        const auto ext7=captain::choose_boundary_corner(7,1,extended);
        require(ext6.formation==8 && ext6.candidate==4 && ext7.formation==9 && ext7.candidate==3,
            "Bit 0 corner flag must shift formations 6/7 to 8/9 and preserve 28:$8571 action nibbles 1..8");
    });
    test("foul ordered region selection and actual side normalization",[&] {
        captain::BoundaryFoulRegionsContent regions{};
        regions.cells[0]={168,180};regions.cells[1]={168,181};regions.cells[4]={239};
        captain::validate_boundary_foul_regions_content(regions);
        require(captain::select_boundary_foul_formation(0,160,80,regions)==0,
            "The first overlapping list must win at the normalized160 boundary");
        require(captain::select_boundary_foul_formation(0,168,88,regions)==1,
            "Each ordered region must retain its own formation index");
        require(captain::select_boundary_foul_formation(11,96,175,regions)==0,
            "Away X must negate modulo256 while Y XOR255 maps175 to80");
        require(captain::select_boundary_foul_formation(0,207,175,regions)==4,
            "The final original region is not an invented coordinate whitelist");
        require(!captain::select_boundary_foul_formation(0,159,80,regions) &&
                !captain::select_boundary_foul_formation(11,97,175,regions) &&
                !captain::select_boundary_foul_formation(0,176,88,regions),
            "Below160 and unmatched region cells must retain plain pass fallback");
    });
    test("foul malformed regions and side reject",[&] {
        captain::BoundaryFoulRegionsContent regions{};
        regions.cells[2]={240};rejects([&]{captain::validate_boundary_foul_regions_content(regions);});
        regions.cells[2].assign(241,1);rejects([&]{captain::validate_boundary_foul_regions_content(regions);});
        regions.cells[2].assign(240,1);captain::validate_boundary_foul_regions_content(regions);
        rejects([&]{captain::select_boundary_foul_formation(1,160,80,regions);});
    });
    if(failures)return 1;
    std::cout<<"Boundary restart content checks passed\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
