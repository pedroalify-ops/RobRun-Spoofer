#pragma once




#include <string>
#include <vector>

namespace sp_ident {

struct Item {
    std::wstring key;
    std::wstring group;
    std::wstring label;
    std::wstring value;
    bool monitored = false;
};

std::vector<Item> capture();



std::vector<std::wstring> make_pair_lines(const std::vector<Item>& before,
                                          const std::vector<Item>& after);

} 
