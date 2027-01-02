// SPDX-License-Identifier: GPL-3.0-only
// RE_Kenshi / KenshiLib 0.5, MSVC v100 x64. Include once in each plugin.
// Adapted from lolulile's Equipment Stat Extension 0.0.152 and AFR 0.0.15.
#pragma once
#include <string>
#include <limits.h>
#include <string.h>
#ifndef LOLU_TAB_TEST
#include <kenshi/gui/OptionsWindow.h>
#include <kenshi/gui/DatapanelGUI.h>
#include <kenshi/gui/DataPanelLine.h>
#include <kenshi/gui/ForgottenGUI.h>
#include <kenshi/Globals.h>
#include <mygui/MyGUI_TabControl.h>
#include <mygui/MyGUI_TabItem.h>
#include <core/Functions.h>
#endif
namespace { namespace LoluOptionsTab {
typedef void (*WindowFn)(OptionsWindow*);
typedef void (*Logger)(const char*,int);
struct Form {
    OptionsWindow* window;
    DatapanelGUI* panel;
    int category;
    bool check(const char* caption,bool* value,const char* hint) {
        DataPanelLine* line=panel->setLineCheckbox(caption,value,category);
        if(!line) return false;
        if(window->tooltip && hint && *hint) line->setToolTip(hint,window->tooltip);
        return true;
    }
};
struct Config {
    const char* id;
    const char* title;
    const char* panelName;
    unsigned priority;
    bool (*build)(Form&);
    void (*save)();
    Logger log;
};
static Config spec;
static WindowFn nextShow=NULL,nextSave=NULL;
static MyGUI::TabItem* owned=NULL;
static DatapanelGUI* ownedPanel=NULL;
static bool started=false;
static const char* const key="lolulile.options.v1";
static void note(const char* text,int value) {
    if(spec.log) { try {spec.log(text,value);} catch(...) {} }
}
// Fixed-width decimal key. All module copies compare the same UTF-8 bytes.
static std::string rank() {
    std::string s("0000000000:");
    unsigned n=spec.priority;
    for(int i=9;i>=0;--i) {s[i]=char('0'+n%10); n/=10;}
    return s+spec.id;
}
static std::string marker(MyGUI::TabItem* tab) {
    if(!tab || !tab->isUserString(key)) return "";
    std::string s=tab->getUserString(key);
    if(s.size()<17 || s.compare(10,6,":lolu.") || strspn(s.c_str(),"0123456789")!=10) return "";
    return s;
}
typedef MyGUI::TabControl Tabs;
    // Tab labels are localized and may have an embedded MyGUI colour tag.
    std::string tabName(MyGUI::TabControl* tabs, size_t i) {
        std::string name=tabs->getItemNameAt(i).asUTF8();
        if(name.size()>=7 && name[0]=='#' && strspn(name.c_str()+1,"0123456789abcdefABCDEF")>=6)
            name.erase(0,7);
        return name;
    }
    bool isMods(const std::string& name) {
        return !_stricmp(name.c_str(),"mods") || !_stricmp(name.c_str(),"mod")
            || name=="\xE3\x83\xA2\xE3\x83\x83\xE3\x83\x89"
            || name=="\xE6\xA8\xA1\xE7\xBB\x84" || name=="\xE6\xA8\xA1\xE7\xB5\x84"
            || name=="\xD0\x9C\xD0\xBE\xD0\xB4\xD1\x8B"
            || name=="\xEB\xAA\xA8\xEB\x93\x9C";
    }
static void order(Tabs* tabs,const char* stage) {
    if(!spec.log || !tabs) return;
    try {
        size_t n=tabs->getItemCount();
        note(stage,(int)n);
        for(size_t i=0;i<n && i<32;++i) {
            std::string name=tabName(tabs,i);
            if(name.size()>48) name="(long)";
            for(size_t j=0;j<name.size();++j)
                if((unsigned char)name[j]<32 || name[j]=='=') name[j]='_';
            note((std::string(stage)+"."+name).c_str(),(int)i);
        }
    } catch(...) {note("tabs.log.error",1);}
}
static bool mine(Tabs* tabs,size_t i) {
    DatapanelGUI** data=tabs->getItemDataAt<DatapanelGUI*>(i,false);
    return owned && tabs->getItemAt(i)==owned && data && *data==ownedPanel;
}
static bool attach(OptionsWindow* win) {
    if(!win || !win->tabs || !gui) return false;
    Tabs* tabs=win->tabs;
    const size_t count=tabs->getItemCount();
    if(!count || count>1024) return false;
    const std::string ownRank=rank();
    size_t anchor=count, firstManaged=count;
    int category=48;
    bool collision=false;
    for(size_t i=0;i<count;++i) {
        std::string id=marker(tabs->getItemAt(i));
        if(!id.empty()) {
            if(id.substr(11)==spec.id) return mine(tabs,i);
            if(firstManaged==count) firstManaged=i;
        } else if(isMods(tabName(tabs,i)) && anchor==count) anchor=i;
        if(tabName(tabs,i)==spec.title) collision=true;
        DatapanelGUI** item=tabs->getItemDataAt<DatapanelGUI*>(i,false);
        if(item && *item && (*item)->currentCategory>=category) {
            if((*item)->currentCategory==INT_MAX) return false;
            category=(*item)->currentCategory+1;
        }
    }
    owned=NULL; ownedPanel=NULL;
    // Never guess which unrelated tab is MODS if its caption is unknown.
    note("tabs.mods.matched",anchor<count);
    size_t pos=anchor;
    for(size_t k=firstManaged;k<anchor;++k) {
        std::string other=marker(tabs->getItemAt(k));
        if(!other.empty() && other>ownRank) {pos=k;break;}
    }
    const size_t selected=tabs->getIndexSelected();
    note("tabs.target",(int)pos);
    std::string caption=spec.title;
    if(collision) caption+=" (Lolu)";
    if(tabs->findItemWith(MyGUI::UString(caption.c_str()))) return false;
    MyGUI::TabItem* tab=tabs->insertItemAt(count,MyGUI::UString(caption.c_str()));
    if(!tab) return false;
    size_t at=count;
    try {
        tab->setVisible(false);
        DatapanelGUI* panel=gui->createDatapanel(spec.panelName,tab,true);
        if(panel) {
            panel->changeCategory(category);
            panel->setLineSpacing(25.0f);
            panel->addSpace(category,1.5f);
            Form form={win,panel,category};
            if(spec.build(form)) {
                tab->setVisible(false);
                tabs->setItemData(tab,panel);
                tab->setUserString(key,ownRank);
                // Move the new page only. MyGUI's insertItemAt swaps with the tail.
                while(at>pos) {tabs->swapItems(at-1,at); --at;}
                if(selected<count && selected>=pos) tabs->setIndexSelected(selected+1);
                owned=tab; ownedPanel=panel;
                note("tabs.category",category);
                return true;
            }
        }
    } catch(...) {note("options.panel.error",1);}
    while(at<count) {tabs->swapItems(at,at+1);++at;}
    tabs->removeItem(tab);
    return false;
}
static void show(OptionsWindow* win) {
    nextShow(win);
    order(win?win->tabs:NULL,"tabs.before");
    bool ok=false;
    try {ok=attach(win);} catch(...) {note("options.tab.error",1);}
    if(!ok) {owned=NULL;ownedPanel=NULL;}
    order(win?win->tabs:NULL,"tabs.after");
    note("options.tab",ok);
}
static void save(OptionsWindow* win) {
    bool ok=false;
    try {
        Tabs* tabs=win?win->tabs:NULL;
        order(tabs,"tabs.save");
        if(owned && tabs && spec.save)
            for(size_t i=0;i<tabs->getItemCount();++i)
                if(mine(tabs,i) && marker(owned)==rank()) {ok=true;break;}
    } catch(...) {ok=false;}
    nextSave(win);
    if(ok) {try {spec.save();} catch(...) {note("options.save.error",1);}}
}
static int install(const Config& cfg) {
    if(started || !cfg.id || strncmp(cfg.id,"lolu.",5) || !cfg.id[5] ||
       !cfg.title || !cfg.panelName || !cfg.build) return 0;
    started=true;
    spec=cfg;
    try {
        intptr_t a=KenshiLib::GetRealAddress(static_cast<void (OptionsWindow::*)()>(&OptionsWindow::show));
        intptr_t b=KenshiLib::GetRealAddress(&OptionsWindow::saveOptions);
        if(!a || !b || a==b) return 0;
        if(KenshiLib::AddHook(b,reinterpret_cast<void*>(&save),&nextSave)!=KenshiLib::SUCCESS || !nextSave) return 0;
        if(KenshiLib::AddHook(a,reinterpret_cast<void*>(&show),&nextShow)!=KenshiLib::SUCCESS || !nextShow) return 1;
        return 2;
    } catch(...) {return -1;}
}
} }
