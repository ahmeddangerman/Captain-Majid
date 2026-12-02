#include "captain/special_move_session.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
unsigned bounded(std::istream& input,unsigned maximum) {
    unsigned value=0;
    if(!(input>>value) || value>maximum)throw std::invalid_argument("Expected a bounded unsigned value");
    return value;
}
std::uint8_t byte(std::istream& input) { return static_cast<std::uint8_t>(bounded(input,255)); }
void end(std::istream& input) {
    input>>std::ws;
    if(!input.eof())throw std::invalid_argument("Trailing command data");
}
SpecialMoveSelectionInput query(std::istream& input) {
    std::string name;if(!(input>>name))throw std::invalid_argument("Missing special namespace");
    SpecialMoveSelectionInput result{};
    if(name=="attack")result.name_space=SpecialMoveNamespace::field_attack;
    else if(name=="defense")result.name_space=SpecialMoveNamespace::field_defense;
    else if(name=="keeper")result.name_space=SpecialMoveNamespace::keeper;
    else throw std::invalid_argument("Unknown special namespace");
    result.raw_type=byte(input);result.action=byte(input);result.ball_variant=byte(input);
    result.mode446=byte(input);result.route621=byte(input);result.story2b=byte(input);
    result.flags448=byte(input);result.flags449=byte(input);
    for(auto& type:result.home_types)type=byte(input);
    return result;
}
void project(const SpecialMoveMenuState& state) {
    std::cout<<unsigned(state.stage)<<' '<<unsigned(state.chooser.cursor)<<' '
        <<(state.chooser.result?int(*state.chooser.result):-1)<<' '
        <<(state.selected_raw_subtype?int(*state.selected_raw_subtype):-1)<<' '
        <<state.inspection.has_value()<<' ';
    if(state.inspection)std::cout<<state.inspection->raw_cost<<' '<<unsigned(state.inspection->effect)<<' '
        <<unsigned(state.inspection->flags)<<' '<<state.inspection->affordable;
    else std::cout<<"-1 -1 -1 -1";
    std::cout<<' '<<(state.normalized_subtype?int(*state.normalized_subtype):-1)<<'\n';
}
}
int main(int argc,char** argv)try {
    using namespace captain;
    if(argc!=2)throw std::invalid_argument("Usage: special-move-session-original-driver RULES_SUFFIX < private-commands");
    std::ifstream input(argv[1],std::ios::binary);
    if(!input)throw std::invalid_argument("Missing private typed rules suffix");
    const auto content=read_special_move_content(input);
    if(input.peek()!=std::char_traits<char>::eof() || input.bad())
        throw std::invalid_argument("Trailing private rules data");
    std::optional<SpecialMoveMenuState> menu{};
    std::string line;
    while(std::getline(std::cin,line)) {
        std::istringstream command_input(line);std::string command;
        if(!(command_input>>command))continue;
        try {
            SpecialMoveMenuState next{};
            if(command=="menu-start") {
                const auto actor=byte(command_input);const auto q=query(command_input);end(command_input);
                next=begin_special_move_menu(actor,q,content);
            } else {
                if(!menu)throw std::invalid_argument("Missing retained menu");
                if(command=="menu-poll") {
                    const auto pressed=byte(command_input);end(command_input);
                    next=poll_special_move_menu(*menu,pressed);
                } else if(command=="menu-inspect") {
                    const auto stamina=static_cast<std::uint16_t>(bounded(command_input,65535));
                    const auto count=bounded(command_input,64);std::vector<FieldDefenseMove> rows(count);
                    for(auto& row:rows) {
                        row.effect=byte(command_input);row.skill_modifier=byte(command_input);
                        row.cost_low=byte(command_input);row.cost_high_flags=byte(command_input);
                    }
                    end(command_input);next=inspect_special_move_menu(*menu,stamina,rows);
                } else if(command=="menu-normalize") {
                    const auto variant=byte(command_input);end(command_input);
                    next=normalize_special_move_attack(*menu,variant);
                } else throw std::invalid_argument("Unknown special menu command");
            }
            menu=next;project(*menu);
        }catch(const std::invalid_argument&){std::cout<<"reject\n";}
    }
    if(!std::cin.eof())throw std::invalid_argument("Malformed special menu stream");
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
