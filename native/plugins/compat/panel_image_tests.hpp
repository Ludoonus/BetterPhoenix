// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include <cstdio>
#include <cstring>

namespace bp::test {
// A 64 by 32 RGBA PNG with red, green, blue and transparent vertical bars.
// Render through the same React tree, layout and GDI+ code as a package.
inline bool localImages(compat::JsCompatRuntime& probe) {
    if (probe.debugRun(R"JS((() => {
        const data="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAEAAAAAgCAYAAACinX6EAAAAUUlEQVR42u3QMQ0AIBAEwbeAA1pqtCAfDUgAEdeR2WQNTN1eN7ntGT3Wia40AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA4H+AB2aAVMQ1MlpvAAAAAElFTkSuQmCC";
        const bytes=Uint8Array.fromBase64(data.slice(data.indexOf(",")+1));
        const url=URL.createObjectURL(new Blob([bytes],{type:"image/png"}));
        const host=document.createElement("div");
        host.id="local-images";
        document.body.insertBefore(host,document.body.firstChild);
        const root=BdApi.ReactDOM.createRoot(host), el=BdApi.React.createElement;
        const paint=src=>root.render(el("div",{style:{width:80,height:80,backgroundColor:"#223344"}},
            el("img",{width:80,height:80,alt:"Local preview",src})));
        const tile=src=>root.render(el("div",{style:{width:80,height:80,backgroundColor:"#223344"}},
            el("div",{id:"panel-tile",style:{width:80,height:80,backgroundImage:"url("+src+")"}})));
        globalThis.imageProbe={
            background:()=>tile(data), revoked:()=>tile(url),
            data:()=>paint(data), revoke:()=>URL.revokeObjectURL(url),
            broken:()=>paint("data:image/png;base64,AAAA"),
            path:()=>paint("file:///missing-preview.png"),
            clear:()=>{root.unmount();host.remove();delete globalThis.imageProbe}
        };
        paint(url);
        return true;
    })())JS")!="true") return false;
    std::vector<uint8_t> frame;
    const auto show=[&](const std::string& css) {
        probe.setPanelCss(css.empty() ? "" : "#local-images img,#panel-tile{"+css+"}");
        probe.tick();
        int w{},h{};
        return probe.paintCompositorSurface(frame,w,h) && w==320 && h>=80 &&
            frame.size()>=4u*320*80;
    };
    const auto at=[&](int x,int y,uint32_t expected) {
        uint32_t actual{};
        std::memcpy(&actual,frame.data()+4*(y*320+x),4);
        if (expected==actual) return true;
        std::printf("FAIL local image pixel %d,%d expected=%08x read=%08x\n",x,y,expected,actual);
        return false;
    };
    constexpr uint32_t bg=0xff223344,red=0xffff2000,green=0xff11dd33,blue=0xff2955ef;
    // At this scale the entire upper-left arc samples opaque green.
    // A binary clipping region leaves stair steps and no blended pixels.
    const auto smoothArc=[&] {
        unsigned mixed{};
        for (int x=14;x<34;++x) for (int y=0;y<13;++y) {
            uint32_t color{};
            std::memcpy(&color,frame.data()+4*(y*320+x),4);
            const auto g=(color>>8)&255;
            if ((color>>24)==255 && g>0x33 && g<0xdd) ++mixed;
        }
        if (mixed<6) std::printf("FAIL local image rounded corner has %u blended pixels\n",mixed);
        return mixed>=6;
    };
    if (!show("") || !at(10,10,red) || !at(30,30,green) || !at(50,55,blue) || !at(70,40,bg) ||
        !show("object-fit:contain") || !at(10,10,bg) || !at(10,30,red) || !at(50,30,blue) ||
        !show("object-fit:cover;border-radius:50%") || !at(1,1,bg) || !at(10,40,green) || !at(70,40,blue) || !smoothArc() ||
        !show("object-fit:cover;object-position:left") || !at(15,40,red) || !at(55,40,green) ||
        !show("object-fit:cover;object-position:100% 50%;border-radius:25%") ||
        !at(1,1,bg) || !at(15,40,blue) || !at(55,40,bg) ||
        !show("object-fit:contain;object-position:bottom") || !at(10,30,bg) || !at(10,70,red) ||
        !show("object-fit:none;object-position:bottom 2px right 4px") ||
        !at(10,50,bg) || !at(16,50,red) || !at(16,79,bg) ||
        !show("object-fit:fill;object-position:100px 0") || !at(10,40,bg) ||
        !show("object-fit:none") || !at(10,22,bg) || !at(36,32,green) ||
        !show("object-fit:scale-down") || !at(10,22,bg) || !at(36,32,green)) return false;
    const auto nearColor=[&](int x,int y,uint32_t expected) {
        uint32_t actual{};
        std::memcpy(&actual,frame.data()+4*(y*320+x),4);
        for (unsigned shift:{0,8,16,24})
            if (std::abs(int((actual>>shift)&255)-int((expected>>shift)&255))>1) return at(x,y,expected);
        return true;
    };
    if (!show("filter:invert(1)") || !at(10,10,0xff00dfff) || !at(70,40,bg) ||
        !show("filter:grayscale(100%)") || !nearColor(10,10,0xff4d4d4d) ||
        !show("filter:sepia()") || !nearColor(10,10,0xff7d6f57) ||
        !show("filter:brightness(0) invert()") || !at(50,55,0xffffffff) ||
        !show("filter:invert() brightness(0)") || !at(50,55,0xff000000) ||
        !show("filter:opacity(0)") || !at(10,10,bg) ||
        !show("--tone:invert(100%);filter:var(--tone) saturate(1) hue-rotate(0turn) contrast(100%);object-fit:cover;border-radius:35%") ||
        !at(1,1,bg) || !at(10,40,0xffee22cc) ||
        !show("filter:brightness(0) blur(2px)") || !at(10,10,red)) return false;
    std::puts("PASS native image filters, rounded textures, alpha, variables, order and unsupported-list fallback");
    if (probe.debugRun("imageProbe.revoke();true")!="true" || !show("") || !at(30,40,bg) ||
        probe.debugRun("imageProbe.data();true")!="true" || !show("") || !at(30,40,green) ||
        probe.debugRun("imageProbe.broken();true")!="true" || !show("") || !at(30,40,bg) ||
        probe.debugRun("imageProbe.path();true")!="true" || !show("") || !at(30,40,bg) ||
        probe.debugRun("imageProbe.background();true")!="true" ||
        !show("") || !at(8,8,red) || !at(24,8,green) || !at(40,8,blue) || !at(56,8,bg) ||
        !at(72,72,red) || !show("background-repeat:repeat-y") || !at(72,72,bg) || !at(24,72,green) ||
        !show("background-size:40px auto;background-repeat:repeat-x;background-position:0 center") ||
        !at(45,10,bg) || !at(45,40,red) || !at(55,40,green) || !at(65,40,blue) || !at(75,40,bg) ||
        !show("background-size:contain;background-repeat:no-repeat;background-position:bottom") ||
        !at(10,10,bg) || !at(10,65,red) || !at(30,65,green) ||
        !show("background-size:cover;background-position:center;border-radius:50%") ||
        !at(1,1,bg) || !at(10,40,green) || !at(70,40,blue) || !smoothArc() ||
        !show("background-size:0 40px") || !at(10,10,bg) ||
        !show("background-image:linear-gradient(#11dd33,#11dd33)") || !at(8,8,red) ||
        !show("background-image:linear-gradient(to right,#ff2000 50%,#11dd33 50%) !important;"
              "background-size:20px 30px;background-repeat:repeat-x") ||
        !at(5,5,red) || !at(15,5,green) || !at(25,5,red) || !at(35,50,bg) ||
        !show("background-image:radial-gradient(circle,#ff2000 80%,#ff2000 100%) !important;"
              "background-position:bottom right;background-size:24px 24px;background-repeat:no-repeat") ||
        !at(12,12,bg) || !at(68,68,red) ||
        probe.debugRun("imageProbe.revoked();true")!="true" || !show("") || !at(30,40,bg) ||
        probe.debugRun("imageProbe.clear();true")!="true") return false;
    std::puts("PASS native CSS background image sizing, tile axes, gradient clips, rounding, alpha and revocation");
    probe.tick();
    std::puts("PASS local image pixels object URL revoke data URI aspect ratio clipping alpha and removal");
    return true;
}

inline bool canvasLabels(compat::JsCompatRuntime& probe) {
    const auto result=probe.debugRun(R"JS((()=>{
        const surface=new OffscreenCanvas(176,72);
        const c=surface.getContext("2d");
        if (c.font!=="10px sans-serif" || c.textAlign!=="start" || c.textBaseline!=="alphabetic")
            return "defaults";
        const empty=new OffscreenCanvas(0,0).getContext("2d");
        if (!(empty.measureText("Empty").width>0) || empty.measureText("").width!==0) return "measure";
        c.save();
        c.font="bold 28px monospace";
        c.font="invalid";
        c.textAlign="center";
        c.textBaseline="middle";
        const m=c.measureText("Worker");
        if (!(m.width>60 && m.actualBoundingBoxAscent>0 && m.actualBoundingBoxDescent>0 &&
              m.fontBoundingBoxAscent>0 && m.fontBoundingBoxDescent>0 &&
              m.actualBoundingBoxLeft>0 && m.actualBoundingBoxRight>0 &&
              c.measureText("Worker ").width>m.width)) return "metrics";
        c.globalAlpha=.5;
        c.translate(10,0);
        c.fillStyle="#ff0000";
        c.fillText("Worker",78,36,52);
        const pixels=c.getImageData(0,0,176,72).data;
        let left=176,right=0,opacity=0;
        for (let i=3;i<pixels.length;i+=4) if (pixels[i]) {
            const x=(i>>2)%176;
            left=Math.min(left,x); right=Math.max(right,x);
            opacity=Math.max(opacity,pixels[i]);
            if (pixels[i-2] || pixels[i-1]) return "ink";
        }
        if (left<60 || left>70 || right<106 || right>116 || opacity<124 || opacity>130)
            return "placement "+[left,right,opacity];
        c.restore();
        if (c.textAlign!=="start" || c.textBaseline!=="alphabetic" || c.font!=="10px sans-serif")
            return "restore";
        c.font="italic 16pt Arial";
        c.globalCompositeOperation="copy";
        c.strokeStyle="#0000ff";
        c.lineWidth=2;
        c.strokeText("Outline",3,28);
        const line=c.getImageData(0,0,176,72).data;
        if (!line.some((v,i)=>i%4===2 && v>200) || line.some((v,i)=>i%4===0 && v)) return "stroke";
        c.fillText("Skip",5,25,0);
        c.lineWidth=10000000;
        if (c.lineWidth!==2 || !c.getImageData(0,0,176,72).data.every((v,i)=>v===line[i])) return "limits";
        let errors=0;
        for (const fail of [()=>c.measureText("x".repeat(2049)),()=>new ImageData(new Uint8Array([2]),1),
            ()=>c.putImageData(new ImageData(1,1),0,0,0,0,1)]) {
            try { fail(); } catch { ++errors; }
        }
        return errors===3 ? "ok" : "invalid";
    })())JS");
    if (result!="ok") {
        std::printf("FAIL canvas text %s %ls\n",result.c_str(),probe.lastError().c_str());
        return false;
    }
    std::puts("PASS canvas native font metrics, alignment, alpha, transform, outline, reset and bounds");
    return true;
}

inline bool canvasImages(compat::JsCompatRuntime& probe) {
    const auto ok=probe.debugRun(R"JS((() => {
        globalThis.drawingCheck="waiting";
        const source=document.createElement("canvas");
        if (!(source instanceof HTMLCanvasElement) || source.width!==300 || source.height!==150 ||
            source.hasAttribute("width") || source.getContext("webgl")!==null) return "element";
        source.width=64;
        source.setAttribute("height","32");
        if (source.getAttribute("width")!=="64" || source.height!==32) return "dimensions";
        const ctx=source.getContext("2d",{willReadFrequently:true});
        if (!(ctx instanceof CanvasRenderingContext2D) || ctx.canvas!==source || ctx!==source.getContext("2d"))
            return "context";
        const pixel=(x,y)=>ctx.getImageData(x,y,1,1).data.join();
        ctx.fillStyle="#ff4400";
        ctx.fillRect(0,0,64,32);
        ctx.save();
        ctx.translate(16,0);
        ctx.scale(2,1);
        ctx.fillStyle="rgb(0, 204, 51)";
        ctx.fillRect(0,0,8,32);
        ctx.restore();
        ctx.clearRect(48,0,16,32);
        if (pixel(3,3)!=="255,68,0,255" || pixel(20,3)!=="0,204,51,255" ||
            pixel(61,3)!=="0,0,0,0" || pixel(-1,0)!=="0,0,0,0") return "paint";
        const buffer=new Uint8ClampedArray([1,2,3,4, 0,0,255,255, 255,0,0,128, 5,6,7,8]);
        const patch=new ImageData(buffer.subarray(4,12),2);
        ctx.putImageData(patch,33,2,0,0,1,1);
        if (pixel(33,2)!=="0,0,255,255" || pixel(34,2)!=="255,68,0,255") return "dirty rectangle";
        ctx.putImageData(patch,-1,2);
        if (pixel(0,2)!=="255,0,0,128" || ctx.createImageData(patch).data.some(Boolean)) return "clip";
        ctx.drawImage(source,0,0,8,8,34,4,8,8);
        const clone=source.cloneNode();
        if (clone.width!==64 || clone.height!==32 || clone.getContext("2d").getImageData(2,2,1,1).data.some(Boolean))
            return "clone";
        let errors=0;
        for (const fail of [()=>new ImageData(4096,4096),()=>new OffscreenCanvas(4097,1),
            ()=>ctx.drawImage(new Image(),0,0),()=>ctx.getImageData(1,2,0,1),
            ()=>new ImageData(new Uint8ClampedArray(7),2,1)]) {
            try { fail(); } catch { ++errors; }
        }
        if (errors!==5) return "bounds";
        const png=source.toDataURL("image/unsupported");
        if (!png.startsWith("data:image/png;base64,iVBOR")) return "png";
        const exported=new Promise(resolve=>source.toBlob(resolve));
        source.width=64;
        if (pixel(5,5)!=="0,0,0,0" || ctx.fillStyle!=="#000000") return "reset";
        source.height=0;
        if (source.toDataURL()!=="data:,") return "empty";
        source.removeAttribute("height");
        if (source.height!==150) return "remove";
        (async () => {
            const file=await exported;
            if (!(file instanceof Blob) || file.type!=="image/png") throw Error("blob");
            const url=URL.createObjectURL(file),img=new Image();
            img.src=url;
            URL.revokeObjectURL(url);
            await img.decode();
            const result=new OffscreenCanvas(48,24),paint=result.getContext("2d");
            paint.imageSmoothingEnabled=false;
            paint.drawImage(img,16,0,16,32,0,0,48,24);
            if (paint.getImageData(4,6,1,1).data.join()!=="0,204,51,255") throw Error("crop");
            const copy=await createImageBitmap(await result.convertToBlob());
            const detached=result.transferToImageBitmap();
            if (copy.width!==48 || detached.height!==24 || paint.getImageData(1,1,1,1).data.some(Boolean))
                throw Error("transfer");
            detached.close();
            if (detached.width) throw Error("closed");
            const host=document.createElement("div");
            document.body.insertBefore(host,document.body.firstChild);
            const root=BdApi.ReactDOM.createRoot(host);
            const ref=BdApi.React.createRef();
            root.render(BdApi.React.createElement("canvas",{ref,width:640,height:320,style:{width:80,height:40}}));
            const target=ref.current.getContext("2d");
            target.drawImage(copy,0,0,640,320);
            copy.close();
            globalThis.drawingPaint=()=>{target.fillStyle="#1234ef";target.fillRect(0,0,640,320);};
            globalThis.drawingRemove=()=>{root.unmount();host.remove();};
            drawingCheck="ready";
        })().catch(e=>drawingCheck=String(e));
        return "ok";
    })())JS");
    if (ok!="ok") {
        std::printf("FAIL canvas contract %s %ls\n",ok.c_str(),probe.lastError().c_str());
        return false;
    }
    std::string state;
    for (int i=0;i<10;++i) {
        probe.tick();
        state=probe.debugRun("drawingCheck");
        if (state!="waiting") break;
    }
    if (state!="ready") {
        std::printf("FAIL canvas export %s\n",state.c_str());
        return false;
    }
    const auto sample=[&](uint32_t expected) {
        probe.tick();
        std::vector<uint8_t> pixels;
        int w{},h{};
        if (!probe.paintCompositorSurface(pixels,w,h) || w!=320 || h<40 || pixels.size()<4*320*40) return false;
        uint32_t color{};
        std::memcpy(&color,pixels.data()+4*(20*w+40),4);
        if (color!=expected) std::printf("FAIL canvas frame expected=%08x actual=%08x\n",expected,color);
        return color==expected;
    };
    if (!sample(0xff00cc33) || probe.debugRun("drawingPaint();true")!="true" || !sample(0xff1234ef) ||
        probe.debugRun("drawingRemove();delete globalThis.drawingRemove;delete globalThis.drawingPaint;delete globalThis.drawingCheck")!="true")
        return false;
    probe.tick();
    std::puts("PASS canvas native pixels crop transforms RGBA clipping PNG bitmap transfer resize React repaint and cleanup");
    return true;
}
} // namespace bp::test
