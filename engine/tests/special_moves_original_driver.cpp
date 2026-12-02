#include "captain/special_move_selection.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
std::uint8_t byte() {
    unsigned value=0;
    if(!(std::cin>>value) || value>255)throw std::invalid_argument("Expected a raw byte");
    return static_cast<std::uint8_t>(value);
}
SpecialMoveSelectionInput query() {
    std::string name;if(!(std::cin>>name))throw std::invalid_argument("Missing special namespace");
    SpecialMoveSelectionInput input{};
    input.raw_type=byte();input.action=byte();input.ball_variant=byte();input.mode446=byte();
    input.route621=byte();input.story2b=byte();input.flags448=byte();input.flags449=byte();
    for(auto& type:input.home_types)type=byte();
    if(name=="attack")input.name_space=SpecialMoveNamespace::field_attack;
    else if(name=="defense")input.name_space=SpecialMoveNamespace::field_defense;
    else if(name=="keeper")input.name_space=SpecialMoveNamespace::keeper;
    else throw std::invalid_argument("Unknown special namespace");
    return input;
}
void project(const RawSpecialMoveChooserState& chooser) {
    std::cout<<unsigned(chooser.cursor)<<' '<<(chooser.result?int(*chooser.result):-1)<<'\n';
}
}
int main(int argc,char** argv)try {
    using namespace captain;
    if(argc!=2)throw std::invalid_argument("Usage: special-moves-original-driver RULES_SUFFIX < private-commands");
    std::ifstream input(argv[1],std::ios::binary);
    if(!input)throw std::invalid_argument("Missing private typed rules suffix");
    const auto content=read_special_move_content(input);
    if(input.peek()!=std::char_traits<char>::eof() || input.bad())
        throw std::invalid_argument("Trailing private rules data");
    std::optional<RawSpecialMoveChooserState> chooser{};
    std::string command;
    while(std::cin>>command) {
        if(command=="catalog" || command=="chooser-start") {
            try {
                const auto selected=select_special_move_options(query(),content);
                if(command=="catalog") {
                    std::cout<<selected.size();for(const auto subtype:selected)std::cout<<' '<<unsigned(subtype);
                    std::cout<<'\n';
                } else {chooser=start_raw_special_move_chooser(selected);project(*chooser);}
            }catch(const std::invalid_argument&){std::cout<<"reject\n";}
        } else if(command=="home-keeper") {
            const auto type=byte();
            try {
                const auto choice=home_keeper_special_choice(type,content);
                if(choice)std::cout<<"1 "<<unsigned(choice->action)<<' '<<unsigned(choice->raw_subtype)<<'\n';
                else std::cout<<"0\n";
            }catch(const std::invalid_argument&){std::cout<<"reject\n";}
        } else if(command=="chooser-poll") {
            const auto pressed=byte();
            try {
                if(!chooser)throw std::invalid_argument("Missing raw chooser");
                const auto next=poll_raw_special_move_chooser(*chooser,pressed);chooser=next;project(*chooser);
            }catch(const std::invalid_argument&){std::cout<<"reject\n";}
        } else throw std::invalid_argument("Unknown special proof command");
    }
    if(!std::cin.eof())throw std::invalid_argument("Malformed special proof stream");
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
