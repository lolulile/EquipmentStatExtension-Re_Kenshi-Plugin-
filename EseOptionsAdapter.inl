// Included inside EseOptions after its translation and persistence code.
bool BuildTab(LoluOptionsTab::Form& form) {
    const Text& t=translations[GetTooltipLanguage()];
    return form.check(t.label,&current.label,t.labelHint) && form.check(t.colors,&current.colors,t.colorHint);
}
void PersistTab() {
    if(writable && !Save()) WriteLog("[ESE] SETTINGS SAVE failed.");
}
void TabReport(const char* key,int value) {
    if(strcmp(key,"options.tab")==0) WriteLog(value?"[ESE] SETTINGS TAB ready.":"[ESE] SETTINGS TAB unavailable.");
}
void Install() {
    try {
        writable=Load();
        if(!writable) {WriteLog("[ESE] SETTINGS LOAD failed. File preserved.");return;}
        LoluOptionsTab::Config cfg={"lolu.ese","ESE","ese_options",100,BuildTab,PersistTab,TabReport};
        if(LoluOptionsTab::install(cfg)!=2) WriteLog("[ESE] SETTINGS hooks unavailable.");
    } catch(...) {WriteLog("[ESE] SETTINGS installation failed.");}
}
