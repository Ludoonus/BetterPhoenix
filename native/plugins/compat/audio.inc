// SPDX-License-Identifier: Apache-2.0
// Lazy, per-realm state. One native handle per open or playing source. Paused
// elements keep only their own Blob, so unused elements can be collected.
R"LOCALAUDIO(
((backend, localWorkers) => {
    const elements=new WeakMap(), active=new Map();
    const [OPEN,REPORT,PLAY,SEEK,CLOSE]=[0,1,2,3,4];
    const [LOADING,,PLAYING,ENDED,FAILED]=[0,1,2,3,4];
    const failure=(name,message)=>Object.assign(new Error(message),{name});
    const unsupported="Choose a local PCM WAV or MP3 Blob or base64 data URL.";
    const unavailable="Audio playback requires an enabled plugin with local output.";
    class AudioState {
        constructor(node) {
            this.node=node;
            this.attrs=Object.create(null);
            this.handle=0;
            this.revision=0;
            this.volume=this.playbackRate=1;
            this.muted=this.loop=false;
            this.paused=true;
            this.promises=[];
            this.reset();
        }
        reset() {
            this.error=this.blob=this.source=null;
            this.rejection=null;
            this.preventAutoplay=false;
            this.position=this.network=this.ready=0;
            this.duration=NaN;
            this.ended=this.playing=this.started=this.scheduled=false;
        }
        fire(name) {
            try { this.node.dispatchEvent(new Event(name)); }
            catch (error) { console.error("Audio event",String(error)); }
        }
        queue(name) {
            const revision=this.revision;
            Promise.resolve().then(()=>{ if (revision===this.revision) this.fire(name); });
        }
        release() {
            if (this.handle) {
                active.delete(this.handle);
                backend(CLOSE,this.handle);
                this.handle=0;
            }
            this.started=this.playing=false;
        }
        settle(error) {
            for (const item of this.promises.splice(0))
                if (error) item.reject(error); else item.resolve();
        }
        reject(code,message,name="NotSupportedError") {
            this.release();
            this.network=3;
            this.ready=0;
            this.paused=true;
            this.error=new MediaError(code,message);
            this.rejection=name;
            this.settle(failure(name,message));
            this.fire("error");
        }
        setSource(source,explicit=false) {
            ++this.revision;
            this.release();
            this.settle(failure("AbortError","The audio source changed."));
            if (this.network===2) this.queue("abort");
            if (this.network) this.queue("emptied");
            this.reset();
            this.paused=true;
            this.source=source;
            if (source===null) return;
            // Capture the registered Blob now. A caller can revoke the object
            // URL immediately after assigning it without breaking this load.
            if (source.startsWith("blob:")) this.blob=localWorkers().lookup(source);
            if (explicit || this.node.preload!=="none" || this.node.autoplay) this.schedule();
            else this.network=1;
        }
        schedule() {
            if (this.scheduled || this.handle) return;
            const version=this.revision;
            this.scheduled=true;
            if (!this.ready) this.network=2;
            Promise.resolve().then(()=>{
                if (version!==this.revision) return;
                this.scheduled=false;
                if (!this.ready) this.fire("loadstart");
                if (version!==this.revision || this.handle) return;
                let id=0;
                try {
                    if (!this.blob && this.source?.startsWith("data:"))
                        this.blob=localWorkers().inlineBlob(this.source);
                    if (this.blob) id=backend(OPEN,localWorkers().contents(this.blob));
                } catch {}
                if (id===-1) return this.reject(4,unavailable,"NotAllowedError");
                if (!id) return this.reject(4,unsupported);
                this.handle=id;
                active.set(id,this);
            });
        }
        play() {
            if (this.error || !this.source)
                return Promise.reject(failure(this.rejection ?? "NotSupportedError",
                    this.error?.message ?? unsupported));
            if (this.playing) return Promise.resolve();
            if (this.ended) { this.ended=false; this.position=0; }
            if (this.paused) { this.paused=false; this.queue("play"); }
            if (!this.handle) this.schedule();
            return new Promise((resolve,reject)=>this.promises.push({resolve,reject}));
        }
        pause() {
            this.preventAutoplay=true;
            if (this.paused) return;
            this.paused=true;
            this.settle(failure("AbortError","Playback was paused."));
            if (this.started) this.release();
            this.queue("timeupdate");
            this.queue("pause");
        }
        controls(name,value) {
            if (name==="volume" && !(value>=0 && value<=1))
                throw failure("IndexSizeError","Volume must be between 0 and 1.");
            if (name==="playbackRate" && !(value>=0.25 && value<=4))
                throw failure("NotSupportedError","Playback rate must be between 0.25 and 4.");
            if (this[name]===value) return;
            this[name]=value;
            if (this.started && !this.apply()) return this.reject(3,"Could not update audio playback.");
            if (name!=="loop") this.queue(name==="playbackRate" ? "ratechange" : "volumechange");
        }
        seek(time) {
            if (!Number.isFinite(time)) throw TypeError("Expected a finite playback time.");
            const to=Math.max(0,Math.min(time,Number.isFinite(this.duration) ? this.duration : time));
            if (this.started && !backend(SEEK,this.handle,to)) throw failure("InvalidStateError","Audio cannot seek.");
            this.position=to;
            this.ended=false;
            if (this.ready) {
                this.queue("seeking");
                this.queue("timeupdate");
                this.queue("seeked");
            }
        }
        apply() {
            return backend(PLAY,this.handle,this.muted ? 0 : this.volume,this.loop,this.playbackRate);
        }
        update(id) {
            if (this.handle!==id) return;
            const info=backend(REPORT,id);
            if (!info || info[0]===FAILED) return this.reject(3,"Windows could not open or play this audio.");
            if (info[0]===LOADING) return;
            if (info[0]===ENDED) {
                // A short sound can finish between two worker ticks.
                if (!this.playing) {
                    this.settle();
                    this.fire("playing");
                    if (this.handle!==id) return;
                }
                this.release();
                this.position=this.duration;
                this.ended=this.paused=true;
                this.queue("timeupdate");
                this.queue("pause");
                this.queue("ended");
                return;
            }
            if (!this.ready) {
                this.duration=info[1];
                this.position=Math.min(this.position,this.duration);
                this.network=1;
                this.ready=1;
                this.fire("durationchange");
                if (this.handle!==id) return;
                this.fire("loadedmetadata");
                if (this.handle!==id) return;
                this.ready=4;
                for (const name of ["loadeddata","canplay","canplaythrough"]) {
                    this.fire(name);
                    if (this.handle!==id) return;
                }
                if (this.paused && !this.preventAutoplay && this.node.autoplay) this.play().catch(()=>{});
            }
            if (this.paused) return this.release();
            if (!this.started) {
                if (this.position>0 && !backend(SEEK,id,this.position))
                    return this.reject(3,"Windows could not seek to this playback time.");
                if (!this.apply()) return this.reject(3,"Windows could not start audio.");
                this.started=true;
            }
            if (info[0]===PLAYING) {
                this.position=info[2];
                if (!this.playing) {
                    this.playing=true;
                    this.tick=Date.now();
                    this.settle();
                    this.fire("playing");
                } else if (Date.now()-this.tick>=200) {
                    this.tick=Date.now();
                    this.fire("timeupdate");
                }
            }
        }
    }
    return {
        element(node) {
            if (!elements.has(node)) elements.set(node,new AudioState(node));
            return elements.get(node);
        },
        update() { for (const [id,state] of [...active]) state.update(id); }
    };
})
)LOCALAUDIO"
