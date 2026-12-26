#pragma once
#include "PanelLanguage.h"
// Drawing primitives for the equipment panels. Coordinates are independent of
// both desktop DPI and game resolution. All silhouettes are drawn locally.
#include "PanelTheme.h"
#include <optional>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string_view>

namespace wm::art {
using namespace Gdiplus;
using Ink=ARGB;
constexpr Ink paper=0xffeee9d9, muted=0xffa7b3af, dim=0xff737f7c, edge=0xff4b504e,
    aqua=0xff85d3da, gold=0xffffd173, green=0xffa6ee79, black=0xff101518,
    field=0xff11181b, bronze=0xff998663, shadow=0xce06090c, error=0xffffa58b;
// The first colors reproduce the original equipment windows. The second
// set follows Hub's blue, paper, ink and muted type on every drawing surface.
struct Palette {
    Ink text,secondary,hint,divider,accent,title,positive,page,input,trim,warning;
};
constexpr Palette ClassicPalette{paper,muted,dim,edge,aqua,gold,green,black,field,bronze,error};
constexpr Palette HubPalette{0xff0b1321,0xff52627a,0xff63748e,0xffc9d3e5,0xff103dd6,
    0xff102349,0xff06705b,0xfff6f8fd,0xffffffff,0xffa8bdeb,0xffb12c45};
inline const Palette& palette(Theme t) {return t==Theme::Light?HubPalette:ClassicPalette;}
constexpr Ink blue=HubPalette.accent, white=0xffffffff, softBlue=0xffe6eeff;
struct Box {
    float x,y,w,h;
    bool has(float a,float b) const {return a>=x && b>=y && a<x+w && b<y+h;}
    Box inset(float n) const {return {x+n,y+n,w-2*n,h-2*n};}
};
enum Align { Left, Center, Right };
struct Brushwork {
    Graphics& g;
    FontFamily family{L"Microsoft YaHei UI"};
    const bool light;
    const Palette& colors;
    std::optional<FontFamily> serif;
    explicit Brushwork(Graphics& canvas,Theme theme=Theme::Classic):
            g(canvas),light(theme==Theme::Light),colors(palette(theme)) {
        if(light){
            serif.emplace(L"Noto Serif SC");
            if(!serif->IsAvailable())serif.reset();
        }
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.SetPageUnit(UnitPixel);
    }
    Ink tone(Ink dark,Ink lightValue) const {return light?lightValue:dark;}
    void fill(Box b,Ink color) {
        SolidBrush brush{Color(color)};
        g.FillRectangle(&brush,b.x,b.y,b.w,b.h);
    }
    void fade(Box b,Ink start,Ink end,bool across=false) {
        LinearGradientBrush brush(RectF{b.x,b.y,b.w,b.h},Color(start),Color(end),
            across?LinearGradientModeHorizontal:LinearGradientModeVertical);
        g.FillRectangle(&brush,b.x,b.y,b.w,b.h);
    }
    void border(Box b,Ink color,float size=1.f) {
        Pen pen{Color(color),size};
        g.DrawRectangle(&pen,b.x,b.y,b.w,b.h);
    }
    void line(float x,float y,float r,float t,Ink c,float size=1.f) {
        Pen pen{Color(c),size};pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
        g.DrawLine(&pen,x,y,r,t);
    }
    void disk(float x,float y,float radius,Ink c) {
        SolidBrush brush{Color(c)};
        g.FillEllipse(&brush,x-radius,y-radius,2*radius,2*radius);
    }
    void ring(float x,float y,float radius,Ink c,float size) {
        Pen pen{Color(c),size};
        g.DrawEllipse(&pen,x-radius,y-radius,2*radius,2*radius);
    }
    void polygon(std::initializer_list<PointF> points,Ink c,Ink outline=0,float size=1.f) {
        SolidBrush brush{Color(c)};
        g.FillPolygon(&brush,points.begin(),int(points.size()));
        if(outline) {
            Pen pen{Color(outline),size};pen.SetLineJoin(LineJoinRound);
            g.DrawPolygon(&pen,points.begin(),int(points.size()));
        }
    }
    void jewel(float x,float y,float r,Ink c,Ink outline=0) {
        polygon({{x,y-r},{x+r,y},{x,y+r},{x-r,y}},c,outline);
    }
    void text(Box b,std::wstring_view s,float size,Ink c,Align align=Left,bool bold=false,
              bool wrap=false,bool display=false) {
        if(s.empty() || b.w<=0) return;
        auto* face=(display && serif && serif->IsStyleAvailable(bold?FontStyleBold:FontStyleRegular))?&*serif:&family;
        Font font(face,size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(wrap?StringFormatFlagsLineLimit:StringFormatFlagsNoWrap);
        fmt.SetAlignment(align==Center?StringAlignmentCenter:align==Right?StringAlignmentFar:StringAlignmentNear);
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        RectF rect{b.x,b.y,b.w,b.h};
        SolidBrush brush{Color(c)};
        // Compact Hub pages retain their hit boxes. Fit short English
        // captions within a readable range before falling back to ellipsis.
        if(ui::english && !wrap && size*float(s.size())*.84f>b.w){
            RectF bounds;
            if(g.MeasureString(s.data(),int(s.size()),&font,PointF(0,0),
                               StringFormat::GenericTypographic(),&bounds)==Ok && bounds.Width>b.w-1){
                float fit=std::max(size*.86f,size*(b.w-1)/std::max(1.f,bounds.Width));
                Font compact(face,fit,bold?FontStyleBold:FontStyleRegular,UnitPixel);
                g.DrawString(s.data(),int(s.size()),&compact,rect,&fmt,&brush);
                return;
            }
        }
        g.DrawString(s.data(),int(s.size()),&font,rect,&fmt,&brush);
    }
    void heading(Box b,std::wstring_view s,float size,Ink c,Align align=Left,bool classicBold=true){
        text(b,s,size,light?colors.text:c,align,light || classicBold,false,light);
    }
    void name(Box b,std::wstring_view s,float size,Ink c) {
        text(b,s,light?size-.3f:size,c,Left,light,false,light);
    }
    // Slanted flags use the same shallow right cut as the platform library.
    void flag(Box b,Ink color,bool lift=false) {
        float x=b.x,y=b.y,w=b.w,h=b.h,cut=std::min(h*.26f,b.w*.11f);
        if(lift){
            polygon({{x+1.8f,y+2},{x+w,y+2},{x+w-cut,y+h},{x+1.8f,y+h}},0xffb9c9ec);
            w-=1.8f;h-=1.8f;
        }
        polygon({{x,y},{x+w,y},{x+w-cut,y+h},{x,y+h}},color);
    }
    void tab(Box b,std::wstring_view caption,bool active,bool hover,float size){
        if(active)flag(b,blue,true);
        else if(hover)flag(b,0xffdce8ff);
        else line(b.x+1,b.y+b.h-1,b.x+b.w-1,b.y+b.h-1,colors.divider);
        if(active || hover)b.w-=std::min(6.f,b.h*.21f);
        text(b,caption,size,active?white:hover?blue:colors.text,Center,true,false,true);
    }
    void control(Box b,std::wstring_view label,float size,bool active,bool over,bool enabled=true){
        if(!enabled){
            fill(b,0xfff0f3f9);
            text(b,label,size,colors.hint,Center);
            return;
        }
        if(active){
            flag(b,over?0xff082ca8:blue);
            b.w-=std::min(5.f,b.h*.16f);
        }else{
            fill(b,over?0xffdce8ff:0xffeef3ff);
            border(b.inset(.5f),over?blue:0xffc2d0ed);
        }
        text(b,label,size,active?white:blue,Center,active || over);
    }
    void sparkle(float x,float y,float r,Ink color) {
        float e=r*.21f;
        polygon({{x,y-r},{x+e,y-e},{x+r,y},{x+e,y+e},{x,y+r},{x-e,y+e},{x-r,y},{x-e,y-e}},color);
    }
    void compass(float x,float y,float r,bool faint=false) {
        const Ink strong=faint?0x1b103dd6:blue,soft=faint?0x13103dd6:0xff8ba3e7;
        ring(x,y,r,soft,.85f);ring(x,y,.77f*r,soft,.65f);
        const int ticks=faint?48:12;
        for(int i=0;i<ticks;i++){
            float a=6.2831853f*i/ticks,dx=std::cos(a)*r,dy=std::sin(a)*r;
            float f=(i%(ticks/4))?.88f:.72f;
            line(x+dx*f,y+dy*f,x+dx*1.05f,y+dy*1.05f,soft,.75f);
        }
        auto state=g.Save();
        g.TranslateTransform(x,y);g.RotateTransform(25.f);
        float t=r*.23f;
        polygon({{0,-r},{t,0},{0,r},{-t,0}},strong);
        polygon({{0,0},{t,0},{0,r*.85f}},faint?0x50ffffff:white);
        g.Restore(state);
        disk(x,y,r*.12f,faint?soft:white);
    }
    void ornament(float x,float y) {
        if(light){
            line(x-5,y,x+5,y,0xffa0b2e7,1);
            sparkle(x,y,7.2f,blue);
        }else{
            jewel(x,y,8,black,bronze);jewel(x,y,4,aqua);
        }
    }
    void languageButton(float w,float h,bool hover,bool focus,bool down){
        // Name the destination in its own script, even for a first-time user.
        const bool compact=w<75;
        fill({0,0,w,h},colors.page);
        const float x=.9f,y=1.2f,bw=w-2*x,bh=h-2*y,d=std::min(bh,compact?13.f:17.f);
        const auto ink=down?(light?white:black):hover?(light?blue:green):colors.accent;
        GraphicsPath path;
        path.AddArc(x,y,d,d,180.f,90.f);
        path.AddArc(x+bw-d,y,d,d,270.f,90.f);
        path.AddArc(x+bw-d,y+bh-d,d,d,0.f,90.f);
        path.AddArc(x,y+bh-d,d,d,90.f,90.f);
        path.CloseFigure();
        SolidBrush face(Color(down?colors.accent:hover?tone(0xff24413e,0xffe2edff):colors.input));
        g.FillPath(&face,&path);
        Pen outline(Color(focus || hover?ink:colors.trim),focus?2.f:1.1f);
        g.DrawPath(&outline,&path);
        float cx=compact?12.f:19.f,cy=h*.5f+(down?1.f:0.f),r=compact?5.7f:8.f;
        ring(cx,cy,r,ink,1.25f);
        Pen meridian{Color(ink),1.1f};
        g.DrawEllipse(&meridian,cx-r*.45f,cy-r,r*.9f,2*r);
        line(cx-r,cy,cx+r,cy,ink,1.05f);
        const float labelX=compact?20.f:30.f;
        text({labelX,down?1.f:0.f,w-labelX-(compact?2.f:7.f),h},
             compact?ui::tr(L"EN",L"中"):ui::tr(L"English",L"中文"),
             compact?12.f:14.2f,ink,Center,true);
    }
    void themeButton(float w,float h,Theme option,bool selected,bool hover,bool focus){
        Box b{0,0,w,h};
        const bool sun=option==Theme::Light;
        Ink on=light?blue:0xff345b52;
        Ink textOn=light?white:0xffaef3e6;
        Ink ink=selected?textOn:hover?(light?blue:green):light?colors.secondary:paper;
        fill(b,selected?on:hover?(light?0xffdbe7ff:0xff30443f):(light?0xffeef3ff:0xff202d30));
        border(b.inset(.55f),selected?(light?blue:aqua):hover?(light?blue:green):light?0xffbdcdec:0xff566460);
        if(focus)border(b.inset(2.1f),selected?textOn:ink,.9f);
        if(w>=55){
            float x=ui::english?10.f:w*.5f-17,y=h*.5f;
            if(sun){
                ring(x,y,3.6f,ink,1.35f);
                for(int i=0;i<8;i++){
                    float a=.7853982f*i;
                    float dx=std::cos(a),dy=std::sin(a);
                    line(x+dx*5.6f,y+dy*5.6f,x+dx*7.1f,y+dy*7.1f,ink,1.3f);
                }
            }else{
                GraphicsPath path;
                path.AddArc(x-6.5f,y-6.5f,13.f,13.f,16.f,239.f);
                path.AddBezier(x-1.68f,y-6.26f,x-3.6f,y-.6f,x+.6f,y+3.9f,x+6.24f,y+1.79f);
                path.CloseFigure();
                SolidBrush moon{Color(ink)};
                g.FillPath(&moon,&path);
                sparkle(x+3,y-3,2.8f,ink);
            }
            b.x+=17;b.w-=17;
        }
        text(b,sun?ui::tr(L"浅色",L"Light"):ui::tr(L"深色",L"Dark"),w>=55?13.2f:12.7f,ink,Center,selected);
    }
    void frame(float w,float h,float title=56) {
        if(light){
            fill({0,0,w,h},white);
            fill({0,0,w,title},colors.page);
            border({.5f,.5f,w-1,h-1},colors.divider);
            line(1,title,w-1,title,colors.divider);
            return;
        }
        fill({0,0,w,h},0xff090e10);
        fade({2,2,w-4,h-4},0xff1b272b,0xff101518);
        fade({5,5,w-10,title-3},0xff203338,0xff131c1f);
        border({1.5f,1.5f,w-3,h-3},0xff81775d,1.5f);
        border({5,5,w-10,h-10},0xff575744);
        for(float x:{0.f,w}) for(float y:{0.f,h}) {
            auto state=g.Save();
            g.TranslateTransform(x,y);
            g.ScaleTransform(x?-1.f:1.f,y?-1.f:1.f);
            polygon({{2,2},{39,2},{19,8},{8,19},{2,39}},0xff5e5747);
            line(3,3,34,3,0xffdec48c);line(3,3,3,34,0xffdec48c);
            line(5,23,23,5,0xffcbb07c,1.4f);
            jewel(8,8,3,black,0xfff3d49c);
            line(23,6,35,6,bronze);line(6,23,6,35,bronze);
            g.Restore(state);
        }
        rule(w,title);
    }
    void rule(float w,float y) {
        if(light){
            line(13,y,w-13,y,colors.divider);
            sparkle(15,y,4.5f,blue);
            line(w-38,y,w-14,y,blue,.85f);
            return;
        }
        line(11,y,w-11,y,0xff696348);
        for(float x:{16.f,w-16.f}) jewel(x,y,3.3f,0xff1a2528,0xffb6a478);
        jewel(w/2,y,4,0xff203338,bronze);
        jewel(w/2,y,1.8f,gold);
    }
    void glow(Box b) {
        if(light){
            fill(b,0xffe4edff);
            border(b.inset(.65f),0xff90abf0);
            fill({b.x,b.y,2.6f,b.h},blue);
            return;
        }
        fade(b,0xff395829,0xff1f3826);
        border(b.inset(1),0xff639946,2);
        border(b.inset(2.5f),0xffabeb63,1.35f);
        border(b.inset(4),0x704fb43c,1.25f);
    }
    void equipped(float x,float y) {
        if(light){
            disk(x,y,6.6f,white);disk(x,y,5.55f,blue);
            line(x-2.4f,y,x-.4f,y+2,white,1.45f);
            line(x-.4f,y+2,x+2.8f,y-2,white,1.45f);
            return;
        }
        disk(x,y,6.4f,0xff081508);
        disk(x,y,5.1f,0xff61d63a);
        disk(x-1.1f,y-1.2f,2.8f,0xffa0f572);
    }
    void emblem(float x,float y) {
        if(light){compass(x,y,15);return;}
        jewel(x,y,17,0xff0c181b,0xffbfa574);
        jewel(x,y,12,0xff20363a,0xff668586);
        for(float f:{-1.f,1.f}) {
            polygon({{x+f*2,y-4},{x+f*18,y-8},{x+f*12,y-1},{x+f*4,y+2}},0xffc7aa70);
            polygon({{x+f*3,y+4},{x+f*11,y+1},{x+f*6,y+6},{x+f*2,y+8}},0xff7ab9b6);
        }
        polygon({{x,y-11},{x+4,y-2},{x,y+10},{x-4,y-2}},0xff97dcdd,black);
        jewel(x,y-2,2,0xff24454c);
    }
    void back(float x,float y,Ink ink) {
        polygon({{x-9,y-2},{x-2,y-8},{x-2,y-4},{x+4,y-4},{x+8,y-1},
                 {x+8,y+4},{x+4,y+7},{x-2,y+7},{x-2,y+5},{x+3,y+5},
                 {x+5,y+3},{x+5,y+0.f},{x+3,y-1},{x-2,y-1},{x-2,y+4}},ink);
    }
    // Armor glyphs in a 32 by 32 square, with a second tint for bevels.
    void glyph(int slot,bool disabled=false) {
        const Ink base=tone(0xffae6971,0xffabc4fd),deep=tone(0xff743f4f,0xff4e77cf),
            bright=tone(0xfff0ae95,0xff15366f),seam=tone(0xff412c34,0xff173673),
            metal=tone(0xffdb9b79,0xffe5efff),cut=tone(0xff1a171e,0xff1a387d);
        if(disabled) {
            ring(16,16,10,tone(0xff4e5756,0xff8d9bb2),2.4f);
            line(5,5,27,27,tone(0xff4e5756,0xff8d9bb2),2.4f);
        } else if(slot==0) {
            polygon({{7,13},{7,9},{11,5},{20,4},{25,9},{26,17},{22,26},{16,29},
                     {14,23},{6,19}},base,bright);
            polygon({{5,12},{17,10},{24,13},{22,16},{14,16},{10,19},{5,18}},cut,seam);
            polygon({{4,10},{10,5},{22,6},{27,11},{18,9},{5,13}},deep,bright);
            polygon({{17,14},{22,13},{20,20},{14,26},{13,21}},metal,deep);
            line(19,24,24,18,bright,1.2f);line(19,27,23,23,bright);
            polygon({{12,7},{4,2},{17,3},{20,7}},base,bright);
        } else if(slot==1) {
            polygon({{8,6},{12,5},{16,9},{20,5},{24,6},{28,14},{23,16},{23,27},{9,27},{9,16},{4,14}},
                    base,bright);
            polygon({{2,13},{3,6},{9,4},{10,9},{7,13}},deep,bright);
            polygon({{30,13},{29,6},{23,4},{22,9},{25,13}},deep,bright);
            polygon({{10,11},{16,14},{22,11},{21,16},{16,19},{11,16}},deep,seam);
            line(11,20,21,20,bright,1.3f);line(10,23,22,23,seam,1.4f);jewel(16,14,2,metal);
        } else if(slot==2) {
            polygon({{9,5},{23,5},{21,18},{24,21},{21,27},{11,28},{8,23},{11,18}},
                    base,bright);
            for(float i:{4.f,8.f,12.f,16.f})
                polygon({{8,i},{24,i},{22,i+3},{10,i+3}},deep,metal);
            for(float x:{12.f,16.f,20.f}) line(x,22,x-1,27,seam,1.6f);
            polygon({{10,18},{6,22},{8,25},{13,20}},base,bright);
        } else if(slot==3) {
            polygon({{7,6},{25,6},{27,16},{30,25},{21,27},{18,16},{14,16},{11,27},{2,25},{5,16}},
                    base,bright);
            polygon({{9,11},{23,11},{21,24},{16,28},{11,24}},deep,metal);
            for(float x:{7.f,25.f}) {
                line(x,14,x+(x<16?-2:2),23,seam,1.8f);
                line(x-2,18,x+2,18,metal);
            }
            polygon({{5,5},{27,5},{26,11},{6,11}},deep,bright);
            jewel(16,8,4,tone(gold,white),seam);line(16,14,16,23,metal,2);
        } else {
            for(float f:{1.f,-1.f}) {
                auto state=g.Save();if(f<0){g.TranslateTransform(32,0);g.ScaleTransform(-1,1);}
                polygon({{5,5},{14,5},{13,16},{14,27},{2,27},{2,23},{6,20},{7,15}},base,bright);
                polygon({{4,4},{14,4},{14,11},{9,14},{5,10}},deep,metal);
                line(7,16,13,16,seam,1.5f);line(6,19,13,19,bright);
                line(3,24,13,24,seam,1.6f);jewel(9,8,2,metal);
                g.Restore(state);
            }
        }
    }
    void icon(Box b,int slot,bool hovered,bool on,bool disabled=false) {
        if(light){
            if(hovered && !disabled){
                fill(b,0xffcdddff);
                border(b.inset(.95f),blue,1.8f);
            }else if(on){
                fill(b,0xffdce9ff);
                border(b.inset(.7f),0xff6a91eb,1.2f);
            }else{
                fill(b,disabled?0xfff0f3f7:0xfff2f6ff);
                border(b.inset(.6f),disabled?0xffe2e7f1:0xffd1ddf4);
            }
        }else if(hovered && !disabled) glow(b);
        else {
            fill(b,disabled?0xff101417:0xff15151b);
            border(b.inset(.7f),disabled?0xff373f41:0xff574c4c,1.1f);
            if(!disabled) border(b.inset(3),0xff31272f);
        }
        auto state=g.Save();g.TranslateTransform(b.x+4,b.y+4);
        g.ScaleTransform((b.w-8)/32,(b.h-8)/32);
        glyph(slot,disabled);
        g.Restore(state);
        if(on) equipped(b.x+b.w-3,b.y+b.h-3);
    }
};
}
