// SPDX-License-Identifier: Apache-2.0
// Exercises the real review pipeline without any network or plugin execution.
void testBetterDiscordCatalog(const fs::path& parent) {
    using linked_css::Resource;
    const auto root=parent/L"store";
    fs::create_directory(root);
    const std::string rev="0123456789abcdef0123456789abcdef01234567";
    const std::string origin="https://raw.githubusercontent.com/sample/collection/";
    const auto prefix=origin+rev+"/Original files/";
    const auto plugin=R"({"id":3,"name":"Zeta","type":"plugin","file_name":"Demo.plugin.js","latest_source_url":")"+
        prefix+R"(Demo.plugin.js","author":{"github_name":"Owner"},"description":"A\nB\u202e C","version":"4"})";
    const auto theme=R"({"id":5,"name":"alpha","type":"theme","file_name":"My Theme.theme.css","latest_source_url":")"+
        prefix+R"(My Theme.theme.css"})";
    const auto changed=[&](std::string from,std::string to) {
        auto copy=plugin;
        copy.replace(copy.find(from),from.size(),to);
        return copy;
    };
    const auto catalog=store::parse("["+plugin+","+theme+","+plugin+","+changed("3,","8,")+","+
        changed("Zeta","Other")+","+changed("3,","2.4,")+","+changed(rev,"main")+","+
        changed("Demo.plugin.js","Different.plugin.js")+",false,{}]");
    require(catalog.entries.size()==2 && catalog.skipped==8 &&
        catalog.entries[0].name==L"alpha" && catalog.entries[0].theme,"Sort and skip malformed or duplicate rows");
    const auto& style=catalog.entries[0];
    const auto& script=catalog.entries[1];
    store::Assessment lookup{};
    lookup.id=3;
    lookup.name=L"alpha";
    require(catalog.find(lookup)==&script,"Use current catalog metadata for a renamed plugin");
    lookup.theme=true;
    require(!catalog.find(lookup),"An ID with a changed type is unavailable");
    lookup.id=5;
    lookup.name=L"Zeta";
    require(catalog.find(lookup)==&style,"Resolve a theme by identity, never by its stale label");
    lookup.id=9;
    require(!catalog.find(lookup),"A removed catalog item must not select a neighbor");
    require(script.result==store::Result::unknown && style.result==store::Result::unknown &&
        script.panel==store::Panel::untested && style.panel==store::Panel::untested &&
        script.off==store::Trial::untested && script.on==store::Trial::untested,
        "A listed ID must not confer a tested result on a different revision");
    for (const auto& test:store::assessments) {
        const auto state=test.result;
        require(!test.name.empty(),"The offline search index needs a readable name for every listing");
        require(store::assess(test.id,test.path,test.theme)==&test && state!=store::Result::unknown &&
            !store::assess(test.id,test.path,!test.theme) &&
            !store::assess(test.id,test.path.substr(1),test.theme) &&
            !store::assess(0,test.path,test.theme),"Match only the tested store revision");
        require(store::matchesFilter(state,test.theme,11,test.panel)==
                (test.panel==store::Panel::controls || test.panel==store::Panel::libraryControls) &&
            (!test.theme || test.panel==store::Panel::untested) &&
            (test.panel==store::Panel::untested || *store::panelLabel(test.panel)),
            "Settings while disabled remain independent of the startup result");
        require(store::matchesFilter(state,test.theme,0) && store::matchesFilter(state,test.theme,test.theme?2:1) &&
            !store::matchesFilter(state,test.theme,test.theme?1:2),"Type filters remain independent of status");
        const auto matchesTrial=[&](unsigned n) {
            return store::matchesFilter(state,test.theme,n,test.panel,test.off,test.on);
        };
        const auto note=store::editorNote(test.panel,test.off,test.on);
        require(matchesTrial(12)==(test.off==store::Trial::saved) &&
                matchesTrial(13)==(test.on==store::Trial::saved) &&
                matchesTrial(14)==(test.off==store::Trial::reset || test.on==store::Trial::reset ||
                                   test.off==store::Trial::unconfirmed || test.on==store::Trial::unconfirmed) &&
                (test.off==store::Trial::untested ? !matchesTrial(11) : (!note.empty() && matchesTrial(11))) &&
                matchesTrial(15)==(state==store::Result::draft && !test.theme) &&
                matchesTrial(16)==(state==store::Result::registered && !test.theme) &&
                (test.on==store::Trial::untested || (!test.theme && !note.empty() &&
                    (state==store::Result::draft || state==store::Result::registered ||
                     (state==store::Result::started && test.panel!=store::Panel::libraryControls) ||
                     (state==store::Result::library && test.panel==store::Panel::controls && test.off!=store::Trial::untested)))),
                "Switch trials require a completed lifecycle or a registered local draft");
        unsigned matches=0;
        for (std::intptr_t i=3;i<static_cast<std::intptr_t>(std::size(store::filters));++i)
            if (store::matchesFilter(state,test.theme,i)) ++matches;
        require(matches==1 && *store::resultLabel(state) && *store::resultNote(state),"One outcome filter per result");
    }
    const auto download=store::source(style);
    require(script.name==L"Zeta" && script.version==L"4" && script.author==L"Owner" && script.description==L"A B C" &&
        script.id=="3" && download && download->resource==Resource::css &&
        download->host=="raw.githubusercontent.com" &&
        download->path=="/sample/collection/"+rev+"/Original%20files/My%20Theme.theme.css","Catalog fields and escaped path");
    for (const std::string name:{"CON.plugin.js","lpt4 .plugin.js","Bad.theme.css","COM1.more.plugin.js",
                                  "A.plugin.js:temp","A.plugin.js.","../A.plugin.js",".bad.plugin.js","A%2fB.plugin.js"}) {
        auto row=script;
        row.file=wide(name);
        row.url=prefix+name;
        require(!store::source(row),"Unsafe store filename");
    }
    for (const auto& url:std::vector<std::string>{
            "https://example.org/a/b/"+rev+"/Demo.plugin.js",origin+"main/Demo.plugin.js",
            origin+rev.substr(1)+"/Demo.plugin.js",prefix+"../Demo.plugin.js",prefix+"%2E%2E/Demo.plugin.js",
            prefix+"Demo.plugin.js?other",prefix+"A\\B/Demo.plugin.js",prefix+"Other.plugin.js",
            "https://raw.githubusercontent.com.extra/a/b/"+rev+"/Demo.plugin.js"}) {
        auto row=script;
        row.url=url;
        require(!store::source(row),"Store origin or path");
    }
    rejects([]{store::parse("{");},"Malformed store JSON");
    rejects([]{store::parse("[]");},"Empty store JSON");
    rejects([]{store::parse(std::string(store::maxListBytes+1,' '));},"Oversized catalog");
    rejects([&]{
        std::string data="["+plugin;
        for (size_t n=0;n<store::maxListings;++n) data+=",0";
        store::parse(data+"]");
    },"Catalog listing limit");
    unsigned calls=0;
    const std::string bytes="/**\n * @name Demo\n * @version 1\n * @author Original\n */\r\nthrow Error('must never run during review');\r\n";
    auto fetch=[&](const auto& link,size_t max) {
        require(link.resource==Resource::plugin && link.host=="raw.githubusercontent.com" &&
                max==store::maxScriptBytes,"Source request size and type");
        ++calls;
        return bytes;
    };
    auto invalid=script;
    invalid.url=origin+"main/Demo.plugin.js";
    rejects([&]{store::review(root,invalid,{},fetch);},"Revalidate before download");
    const auto chosen=store::review(root,script,{},fetch);
    require(calls==1 && chosen.size()==1 && chosen[0].ready() &&
            chosen[0].name==L"Demo" && chosen[0].author==L"Original" &&
            *chosen[0].script.bytes==bytes && !fs::exists(root/L"plugins/Demo.plugin.js"),
            "Read metadata from the exact selected bytes, no installation");
    write(root/L"plugins/Local.plugin.js",bytes);
    const auto duplicate=store::review(root,script,{},fetch);
    require(!duplicate.front().ready() && !duplicate.front().issue.empty(),"Exclude a locally installed ID");
    const auto file=[&](std::string value) {
        return store::review(root,style,{},[&](const auto& link,size_t limit) {
            require(link.resource==Resource::css && limit==theme_source::maxBytes,"Theme request limit");
            return value;
        });
    };
    rejects([&]{file("");},"Empty download");
    rejects([&]{file(std::string("A\0B",3));},"NUL in file");
    rejects([&]{file(std::string(theme_source::maxBytes+1,'a'));},"Oversized theme");
    rejects([&]{file("@import './local.css';");},"Unapproved sidecar");
    const std::string css="/** @name Sky */\r\n@import 'https://example.org/style.css';\r\n:root{--accent:#00f}";
    const auto reviewed=file(css);
    const auto& item=reviewed.front();
    require(item.ready() && item.theme && item.theme->original==css && item.theme->imports.pending.size()==1,
            "Retain original CSS and request permission for linked styles");
    const auto known=store::review(root,style,{{item.theme,false}},[&](const auto&,size_t) {return css;});
    require(!known.front().ready(),"Already imported theme");
    std::cout<<"PASS BetterDiscord catalog pinned origins limits duplicates disabled review and linked CSS approval\n";
}
