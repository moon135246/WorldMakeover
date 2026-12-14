#pragma once
#include <string_view>

namespace wm {
// Checked in the housekeeper menu, in native order. Winter shares the
// default face and hair. Use the original body, never a face or list index.
struct HandlerCostume { const char* body; const wchar_t* title; };
inline constexpr HandlerCostume handlerCostumes[] = {
    {R"(npc\npc002\mod\npc002)", L"接待员的服装"},
    {R"(npc\npc002\mod\npc002_010\npc002_010)", L"旅行团的招牌人物"},
    {R"(npc\npc002\mod\npc002_020\npc002_020)", L"新大陆三星主厨上衣"},
    {R"(npc\npc002\mod\npc002_030\npc002_030)", L"春丽套装"},
    {R"(npc\npc002\mod\npc002_040\npc002_040)", L"蜜虫长尾裙"},
    {R"(npc\npc002\mod\npc002_050\npc002_050)", L"大胆的缠腰布"},
    {R"(npc\npc002\mod\npc002_060\npc002_060)", L"恶作剧的迷人礼服"},
    {R"(npc\npc002\mod\npc002_070\npc002_070)", L"蓬松柔软雪大衣"},
    {R"(npc\npc002\mod\npc002_080\npc002_080)", L"艾露猫装扮"},
    {R"(npc\npc002\mod\npc002_100\npc002_100)", L"接待员的服装(冬装)"},
    {R"(npc\npc002\mod\npc002_160\npc002_160)", L"可可特村的接待员"},
    {R"(npc\npc002\mod\npc002_170\npc002_170)", L"暴君"},
    {R"(npc\npc002\mod\npc002_140\npc002_140)", L"美丽的短洋装"},
    {R"(npc\npc002\mod\npc002_150\npc002_150)", L"电脑编辑者"},
    {R"(npc\npc002\mod\npc002_110\npc002_110)", L"深红的佛朗明哥舞衣"},
    {R"(npc\npc002\mod\npc002_120\npc002_120)", L"热情桑巴"},
    {R"(npc\npc002\mod\npc002_130\npc002_130)", L"可爱的小恶魔"},
};
inline constexpr int handlerCount=int(sizeof(handlerCostumes)/sizeof(handlerCostumes[0]));
inline int handlerIndex(std::string_view body) {
    for(int i=0;i<handlerCount;++i) if(body==handlerCostumes[i].body)return i;
    return -1;
}
}
