// SPDX-License-Identifier: Apache-2.0
// Keep the actual player and its state machine out of workers that don't use it.
R"AUDIOELEMENT(
    let audioFor;
    class MediaError {
        constructor(code,message) { this.code=code; this.message=message; }
    }
    for (const target of [MediaError,MediaError.prototype])
        Object.assign(target,{MEDIA_ERR_ABORTED:1, MEDIA_ERR_NETWORK:2, MEDIA_ERR_DECODE:3, MEDIA_ERR_SRC_NOT_SUPPORTED:4});
    function audioAttribute(node,name,value) {
        if (!nodes.has(node) || node.tagName!=="AUDIO") throw TypeError("Expected a plugin audio element");
        const state=audioFor(node);
        const old=state.attrs[name] ?? null;
        if (value===null) delete state.attrs[name];
        else state.attrs[name]=value;
        if (old!==value) ++collectionVersion;
        if (mutations.active) mutations.attributes(node,name,old);
        if (name==="src") state.setSource(value);
        else if (name==="loop") state.controls("loop",value!==null);
        else if (name==="muted") state.controls("muted",value!==null);
    }
    const audioFields=new Set(["src","loop","autoplay","preload","muted"]);
    class HTMLMediaElement extends HTMLElement {
        [imageKey](name) { return audioFor(this).attrs[name] ?? this.props?.[name] ?? null; }
        get src() { return this[imageKey]("src") ?? ""; }
        set src(value) { audioAttribute(this,"src",String(value)); }
        get currentSrc() { return audioFor(this).source ?? ""; }
        get preload() { return this[imageKey]("preload") ?? ""; }
        set preload(value) { audioAttribute(this,"preload",String(value)); }
        get autoplay() { return this[imageKey]("autoplay")!==null; }
        set autoplay(value) { audioAttribute(this,"autoplay",value ? "" : null); }
        get loop() { return audioFor(this).loop; }
        set loop(value) { audioAttribute(this,"loop",value ? "" : null); }
        get muted() { return audioFor(this).muted; }
        set muted(value) { audioFor(this).controls("muted",!!value); }
        get defaultMuted() { return this[imageKey]("muted")!==null; }
        set defaultMuted(value) { audioAttribute(this,"muted",value ? "" : null); }
        get volume() { return audioFor(this).volume; }
        set volume(value) { audioFor(this).controls("volume",Number(value)); }
        get playbackRate() { return audioFor(this).playbackRate; }
        set playbackRate(value) { audioFor(this).controls("playbackRate",Number(value)); }
        get paused() { return audioFor(this).paused; }
        get ended() { return audioFor(this).ended; }
        get duration() { return audioFor(this).duration; }
        get currentTime() { return audioFor(this).position; }
        set currentTime(value) { audioFor(this).seek(Number(value)); }
        get networkState() { return audioFor(this).network; }
        get readyState() { return audioFor(this).ready; }
        get error() { return audioFor(this).error; }
        load() { const s=audioFor(this); s.setSource(s.attrs.src ?? null,true); }
        play() { return audioFor(this).play(); }
        pause() { audioFor(this).pause(); }
        canPlayType(type) {
            return /^audio\/(?:x-wav|wav|wave|mpeg|mp3)$/i.test(String(type).trim()) ? "maybe" : "";
        }
    }
    for (const target of [HTMLMediaElement,HTMLMediaElement.prototype])
        Object.assign(target,{HAVE_NOTHING:0,HAVE_METADATA:1,HAVE_CURRENT_DATA:2,HAVE_FUTURE_DATA:3,
            HAVE_ENOUGH_DATA:4,NETWORK_EMPTY:0,NETWORK_IDLE:1,NETWORK_LOADING:2,NETWORK_NO_SOURCE:3});
    class HTMLAudioElement extends HTMLMediaElement {}
    function Audio(src) {
        if (!new.target) throw TypeError("Use new Audio()");
        const node=document.createElement("audio");
        node.preload="auto";
        if (src!==undefined) node.src=src;
        return node;
    }
    Audio.prototype=HTMLAudioElement.prototype;
)AUDIOELEMENT"
