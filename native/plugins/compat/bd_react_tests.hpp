// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include <fstream>

namespace bp::test {
inline bool reactUtilities(HWND client,const fs::path& workspace) {
    const auto script=workspace/L"LocalComponents.plugin.js";
    std::ofstream(script)<<R"JS(
        /** @name LocalComponents */
        module.exports = {
            start() {
                const {React:R, ReactDOM, ReactUtils:u} = new BdApi("LocalComponents");
                const h=R.createElement;
                function expect(ok, message) { if (!ok) throw Error(message); }
                expect(u === BdApi.ReactUtils && !u.rootInstance, "scope");
                const container=document.createElement("div"), target=document.createElement("div");
                container.id="app-mount";
                document.body.append(container, target);
                let owner, second, count=0, other=0, releases=0;
                const extra=document.createElement("span");
                extra.textContent="native";
                const wrapper=u.wrapElement([extra]);
                const library={
                    Counter({title}) {
                        const [value,set]=R.useState(7);
                        R.useEffect(()=>()=>++releases,[]);
                        ++count;
                        return h("button",{id:"sample",onClick(){set(v=>v+1);}},title+value);
                    }
                };
                function Peer() { ++other; return null; }
                class Tooltip extends R.Component {
                    render() { return this.props.children; }
                }
                class View extends R.Component {
                    render() {
                        return h(Tooltip,null,h("div",null,h(library.Counter,{title:this.props.title}),
                            h(Peer), h(wrapper), ReactDOM.createPortal(h("span",{id:"portal"},"tip"),target)));
                    }
                }
                const root = ReactDOM.createRoot(container);
                const draw=title=>root.render(h(View,{title,ref:value=>{ owner=value; }}));
                draw("A");
                const node=document.getElementById("sample"), portal=document.getElementById("portal");
                expect(u.rootInstance?.stateNode.containerInfo===container && node.textContent==="A7","committed root");
                expect(u.getOwnerInstance(node)===owner && u.getOwnerInstance(portal)===owner,"class and portal");
                expect(u.getOwnerInstance(node,{include:["Tooltip"]}) instanceof Tooltip,"include");
                expect(u.getOwnerInstance(node,{exclude:["Tooltip","View"]})===null &&
                    u.getOwnerInstance(node,{filter:v=>false})===null, "exclude and filter");
                expect(u.getInternalInstance(extra)===null && extra.parentNode.className==="react-wrapper" &&
                    u.getInternalInstance(undefined)===null, "plain element");
                draw("B");
                expect(u.getInternalInstance(node)?.memoizedProps.children==="B7","stale alternate");
                ReactDOM.flushSync(()=>u.getInternalInstance(node).memoizedProps.onClick());
                expect(node.textContent==="B8","state update before targeted render");
                const peer=other, prior=count;
                u.rerenderComponent(library.Counter,()=>false);
                expect(count===prior,"rerender filter");
                const cancel=BdApi.Patcher.after("LocalComponents",library,"Counter",(_,args,output)=>
                    R.cloneElement(output,null,output.props.children+"!"));
                u.rerenderComponent([library,"Counter"]);
                expect(node.textContent==="B8!" && count===prior+1 && other===peer && releases===0, "targeted refresh "+JSON.stringify([node.textContent,document.getElementById("sample")?.textContent,prior,count,peer,other,releases]));
                cancel();
                u.rerenderComponent(library.Counter);
                expect(node.textContent==="B8" && count===prior+2 && other===peer && releases===0, "revert");
                const secondRoot=ReactDOM.createRoot(target.appendChild(document.createElement("div")));
                secondRoot.render(h(View,{title:"C",ref:value=>{second=value;}}));
                const sibling=target.querySelector("button");
                expect(u.rootInstance?.stateNode.containerInfo===container && u.getOwnerInstance(sibling)===second &&
                    u.getOwnerInstance(node)===owner,"multi-root");
                secondRoot.unmount();
                expect(!u.getInternalInstance(sibling) && u.getOwnerInstance(node)===owner,"retire one root");
                root.unmount();
                expect(!u.rootInstance && !u.getInternalInstance(node) && !u.getInternalInstance(portal) &&
                    !extra.parentNode && releases===2, "root cleanup");
                let effects=0;
                function Child(props,ref) {
                    const [x]=R.useState(()=>6);
                    R.useEffect(()=>{++effects;},[]);
                    return h("span",{ref},props.label+x);
                }
                const type=R.memo(R.forwardRef(Child));
                expect(u.getType(type)===Child && u.wrapInHooks(type)({label:"p"}).props.children==="p6" &&
                    u.wrapInHooks(type,{useState:()=>[3]})({label:"q"}).props.children==="q3" && effects===0,
                    "hook preview");
                let threw=false;
                try { u.wrapInHooks(()=>{throw Error("expected");})({}); } catch { threw=true; }
                expect(threw,"hook exception");
                const patcher=u.createNodePatcher();
                const ref=R.createRef();
                const one=h(type,{label:"D",ref});
                patcher.patch(one,(props,result)=>R.cloneElement(result,null,result.props.children+"!"));
                const again=h(type,{label:"E",ref});
                patcher.patch(again,()=>null);
                expect(again.type===one.type,"per-patcher wrapper identity");
                const live=ReactDOM.createRoot(container);
                live.render(one);
                expect(ref.current?.textContent==="D6!" && effects===1,"wrapped memo and ref");
                patcher.destroy();
                live.render(again);
                expect(ref.current?.textContent==="E6" && effects===1,"destroy retained original");
                let classInstance;
                const patch=u.createNodePatcher();
                const component=h(Tooltip,null,h("span",null,"class"));
                patch.patch(component,(props,res,instance)=>{classInstance=instance;});
                live.render(component);
                expect(classInstance instanceof Tooltip && container.firstChild.textContent==="class","class callback");
                // Version-one hosts shipped inside older compiled packages.
                // Their empty props update must preserve React-managed children.
                const legacy=document.createElement("section");
                Object.assign(legacy,{props:{},className:"",id:""});
                const explicit=document.createTextNode("label");
                legacy.append(explicit);
                legacy.textContent="";
                expect(legacy.firstChild===explicit,"legacy explicit text lost");
                const nested=legacy.appendChild(document.createElement("input"));
                legacy.textContent="";
                expect(legacy.lastChild===nested && nested.parentNode===legacy,"legacy component removed");
                legacy.replaceChildren();
                legacy.textContent="direct";
                legacy.textContent="";
                expect(!legacy.firstChild,"legacy scalar text not cleared");
                const prose=document.createElement("p"),mark=document.createElement("b");
                mark.textContent="middle";
                prose.append("left ",mark," right");
                expect(prose.textContent==="left middle right" && prose.children.length===1 &&
                    prose.nodeValue===null && mark.firstChild.nodeType===3,"nested DOM text");
                mark.firstChild.nodeValue="bold";
                expect(prose.textContent==="left bold right","live text");
                prose.textContent="single";
                expect(mark.parentNode===null && prose.firstChild.nodeValue==="single","replace descendants");
                prose.textContent=null;
                expect(!prose.firstChild && prose.textContent==="","clear contents");
                const {Tooltip:Hint, Spinner} = new BdApi("LocalComponents").Components;
                let received;
                const caption=h("span",null,"Queued ",h("b",null,3),h("br"),"items");
                live.render(h(Hint,{text:caption,position:"right"}, props => {
                    received=props;
                    return h("button",props,"Status");
                }));
                expect(received.title==="Queued 3\nitems" &&
                    container.firstChild.props.title===received.title &&
                    container.firstChild.props["data-tooltip-position"]==="right", "rich tooltip");
                live.render(h(Hint,{text:"hidden",hide:true},h("button",{title:"fallback"},"Status")));
                expect(container.firstChild.props.title==="fallback","hidden tooltip");
                live.render(h(Spinner,{type:Spinner.Type.SPINNING_CIRCLE_SIMPLE,className:"busy"}));
                expect(Spinner===BdApi.Components.Spinner && container.querySelectorAll(".bd-spinner-item").length===8 &&
                    container.firstChild.props.role==="status" && container.firstChild.className.includes("busy"),
                    "shared spinner");
                live.render(h(Spinner,{type:Spinner.Type.LOW_MOTION}));
                expect(container.querySelector(".bd-spinner-item").props.style.animation==="none", "quiet indicator");
                live.render(h("div",null,"plain"));
                live.render(h("div",null,h("b",null,"bold")," plus ",h("i",null,"italic")));
                expect(container.firstChild.textContent==="bold plus italic" &&
                    container.firstChild.children.length===2,"React nested transition");
                live.render(h("div",null,"plain again"));
                expect(container.textContent==="plain again" && !container.firstChild.children.length,"reset content");
                let caught=0;
                class Boundary extends R.Component {
                    state={failed:false};
                    static getDerivedStateFromError() { return {failed:true}; }
                    componentDidCatch() { ++caught; }
                    render() { return this.state.failed ? h("span",null,"fallback") : this.props.children; }
                }
                function Broken() { throw Error("missing view"); }
                live.render(h("div",null,h(Boundary,null,h(Broken)),h("span",null,"sibling")));
                expect(container.firstChild.textContent==="fallbacksibling" && caught===1,"caught render");
                let rejected=false;
                try { live.render(h(Broken)); } catch (e) { rejected=e.message==="missing view"; }
                expect(rejected && !container.firstChild, "uncaught render");
                live.render(h("div",null,"recovered"));
                expect(container.firstChild.textContent==="recovered","render after failure");
                live.unmount();
                container.remove(); target.remove();
            },
            stop() {}
        };
    )JS";
    for (int i=0;i<2;++i) {
        compat::JsCompatRuntime runtime(client,{},script);
        if (!runtime.start() || !runtime.invokeLifecycle("start") || !runtime.invokeLifecycle("stop")) {
            std::printf("FAIL ReactUtils %.260ls %.260ls\n",runtime.error().c_str(),runtime.lastError().c_str());
            return false;
        }
    }
    std::puts("PASS BetterDiscord ReactUtils current ownership, portals, hooks, wrapper identity, targeted refresh and teardown");
    return true;
}
} // namespace bp::test
