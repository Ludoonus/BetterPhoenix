// SPDX-License-Identifier: Apache-2.0
// A per-worker queue. Native code never receives a plugin callback or JS object.
R"SPEECH(
native => {
    class Target {
        constructor() { this.listeners = new Map(); }
        addEventListener(type, fn, options) {
            if (!fn || options?.signal?.aborted) return;
            if (!this.listeners.has(type)) this.listeners.set(type, new Map());
            const entries = this.listeners.get(type);
            if (!entries.has(fn)) entries.set(fn, options);
        }
        removeEventListener(type, fn) { this.listeners.get(type)?.delete(fn); }
        dispatchEvent(event) {
            const type = event.type;
            const call = fn => {
                try { typeof fn === "function" ? fn.call(this, event) : fn.handleEvent(event); }
                catch (e) { console.error("Speech event", String(e)); }
            };
            const entries = this.listeners.get(type);
            if (entries) for (const [fn, options] of [...entries]) {
                if (!entries.has(fn) || options?.signal?.aborted) continue;
                if (options?.once) entries.delete(fn);
                call(fn);
            }
            if (this["on" + type]) call(this["on" + type]);
            return true;
        }
    }
    class SpeechSynthesisUtterance extends Target {
        constructor(text = "") {
            super();
            Object.assign(this, { text: String(text), lang: "", volume: 1, pitch: 1, rate: 1, voice: null });
        }
    }
    class SpeechSynthesisVoice {
        constructor(name, lang, selected) {
            const voiceURI = "urn:windows:speech:" + encodeURIComponent(lang) + ":" + encodeURIComponent(name);
            Object.assign(this, { name, lang, voiceURI, default: selected, localService: true });
            Object.freeze(this);
        }
    }
    let voices, current, paused = false;
    const queue = [];
    function list() {
        return voices ??= native(0).map(args => new SpeechSynthesisVoice(...args));
    }
    function emit(row, type, error) {
        const item = row.item;
        item.dispatchEvent({ type, error, utterance: item, target: item, currentTarget: item,
            elapsedTime: row.start ? (Date.now() - row.start) / 1000 : 0, charIndex: type === "end" ? row.text.length : 0 });
    }
    function start() {
        if (current || paused || !queue.length) return;
        const row = current = queue.shift();
        const available = list();
        let index = available.indexOf(row.voice);
        if (index < 0 && row.lang) {
            const language = row.lang.toLowerCase();
            index = available.findIndex(v => v.lang.toLowerCase() === language);
            if (index < 0) index = available.findIndex(v => v.lang.toLowerCase().split("-")[0] === language.split("-")[0]);
        }
        if (index < 0) index = Math.max(0, available.findIndex(v => v.default));
        const error = !available.length ? "voice-unavailable" :
            !row.text || row.text.length > 4096 ? "text-too-long" :
            !native(1, index, row.text, row.rate, row.pitch, row.volume) ? "synthesis-failed" : "";
        if (error) Promise.resolve().then(() => {
            if (current !== row) return;
            current = undefined;
            emit(row, "error", error);
            start();
        });
    }
    class SpeechSynthesis extends Target {
        getVoices() { return list().slice(); }
        get pending() { return queue.length > 0; }
        get speaking() { return !!current; }
        get paused() { return paused; }
        speak(item) {
            if (!(item instanceof SpeechSynthesisUtterance)) throw TypeError("Expected a SpeechSynthesisUtterance");
            if (queue.length >= 16) throw RangeError("Speech queue is full");
            queue.push({ item, text: String(item.text), lang: String(item.lang), voice: item.voice,
                rate: Number(item.rate), pitch: Number(item.pitch), volume: Number(item.volume) });
            start();
        }
        pause() {
            if (paused) return;
            paused = true;
            if (current && native(2)) emit(current, "pause");
        }
        resume() {
            if (!paused) return;
            paused = false;
            if (current && native(3)) emit(current, "resume");
            start();
        }
        cancel() {
            native(4);
            const active = current, removed = queue.splice(0);
            current = undefined;
            if (active) emit(active, "error", "interrupted");
            for (const row of removed) emit(row, "error", "canceled");
        }
    }
    function update(status) {
        const row = current;
        if (!row) return;
        if (!row.start && status !== 3) {
            row.start = Date.now();
            emit(row, "start");
        }
        if (status === 1 || current !== row) return;
        current = undefined;
        if (status === 2) emit(row, "end");
        else emit(row, "error", "synthesis-failed");
        start();
    }
    return { speechSynthesis: new SpeechSynthesis(), SpeechSynthesis, SpeechSynthesisVoice,
        SpeechSynthesisUtterance, update };
}
)SPEECH"
