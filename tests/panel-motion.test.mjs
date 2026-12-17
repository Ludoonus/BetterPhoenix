// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';

const file = relative => readFile(new URL('../' + relative, import.meta.url), 'utf8');
const base = 'native/plugins/compat/';
// Match the production translation unit, including newly added handlers.
const template = await file(base + 'panel_layout.inc');
const include = /^#include "(\w+\.inc)"/gm;
const fragments = new Map();
for (const [, name] of template.matchAll(include)) fragments.set(name, await file(base + name));
const matcher = fragments.get('selectors.inc');
const layout = template.replace(include, (_, name) => fragments.get(name));
function source(text) {
  return [...text.matchAll(/R"(\w+)\(([\s\S]*?)\)\1"/g)].map(m => m[2]).join('');
}
const upstream = 'plugins/spotify-controls-js/upstream/';
const player = await file(upstream + 'spotifyStyles.css');
const controls = await file(upstream + 'hoverOnly.css');

function create(css, props = {}, children = [], parseColor = () => assert.fail("unexpected native color"), measure, picture, filter) {
  const target = { tagName: 'DIV', ...props, childNodes: children };
  for (const child of children) child.parentNode = target;
  const body = { tagName: 'BODY', childNodes: [target] };
  target.parentNode = body;
  const document = { body, head: { childNodes: [{ tagName: 'STYLE', textContent: css }] } };
  const renderer = runInNewContext(source(layout), { document, window: { innerWidth: 1200, innerHeight: 800 } }, { timeout: 1000 })(parseColor,measure,undefined,picture,filter);
  return {
    document,
    paint(time, reduced = false) { return renderer.paint(320, false, '', time, reduced); },
    key(value) { return renderer.event(0,0,'key:'+value); },
    click(x,y) { return renderer.event(x,y,'click'); },
    move(x,y) { return renderer.event(x,y,'hover'); },
    press(id) { return renderer.event(0,0,'press',id); },
    hover(on, y = 15) { renderer.event(on ? 15 : -1, on ? y : -1, 'hover'); }
  };
}

test('replacing plugin styles keeps cascade, local variables and selector limits independent', () => {
  const base = ':root{--accent:#123456}.tile{height:22px;background:var(--accent)}';
  const ui = create(base, { className: 'tile' });
  const styles = ui.document.head.childNodes;
  const tab = { tagName: 'STYLE', textContent: '.tile{--accent:#abcdef;height:30px!important}' };
  const frame = time => {
    const [height, ops] = ui.paint(time);
    return [height, ops.find(op => op[0] === 0)[5] & 0xffffff];
  };
  assert.deepEqual(frame(0), [22, 0x123456]);
  styles.push(tab);
  assert.deepEqual(frame(1), [30, 0xabcdef]);
  tab.textContent = '.other{--accent:#abcdef;height:30px!important}';
  assert.deepEqual(frame(2), [22, 0x123456]);
  tab.textContent = '@media (max-width:500px){.tile{--accent:#abcdef;height:30px!important}}';
  assert.deepEqual(frame(3), [22, 0x123456]);
  tab.textContent = tab.textContent.replace('max-width', 'min-width');
  assert.deepEqual(frame(4), [30, 0xabcdef]);
  tab.textContent = '.tile{height:1px}'.repeat(512);
  assert.throws(() => ui.paint(5), /Too many/);
  styles.pop();
  assert.deepEqual(frame(6), [22, 0x123456]);
  styles[0].textContent = base.replace('22px', '28px');
  assert.deepEqual(frame(7), [28, 0x123456]);
});

test('personal colors override root declarations, leave local colors intact and restore on the next paint', () => {
  const css = ':root{--background-primary:#bbaadd!important}' +
    '.box{height:32px;background:var(--background-primary)}' +
    '.inside{--background-primary:#123456;height:12px;background:var(--background-primary)}';
  const ui = create(css, { className: 'box' }, [{ tagName: 'DIV', className: 'inside', childNodes: [] }]);
  const palette = Symbol.for('betterphoenix.palette');
  const overrides = Symbol.for('betterphoenix.paletteOverrides');
  const fill = time => Array.from(ui.paint(time)[1]).filter(op => op[0] === 0).map(op => op[5] & 0xffffff);
  ui.document[palette] = Object.freeze({ '--background-primary': '#804020' });
  assert.deepEqual(fill(0), [0xbbaadd, 0x123456]);
  ui.document[overrides] = ui.document[palette];
  assert.deepEqual(fill(1), [0x804020, 0x123456]);
  ui.document[overrides] = Object.freeze({ '--background-primary': '#000000' });
  assert.deepEqual(fill(2), [0x000000, 0x123456]);
  delete ui.document[overrides];
  assert.deepEqual(fill(3), [0xbbaadd, 0x123456]);
});

test('old and new names style controls in either direction and remain independent when both are given', () => {
  const pairs = [
    ['input-background','input-background-default'],
    ['background-modifier-hover','background-mod-subtle'],
    ['background-modifier-active','background-mod-normal'],
    ['background-modifier-selected','background-mod-strong'],
    ['button-filled-brand-background','control-primary-background-default'],
    ['button-filled-brand-background-hover','control-primary-background-hover'],
    ['button-secondary-background','control-secondary-background-default'],
    ['button-secondary-background-hover','control-secondary-background-hover']
  ];
  for (const [old, current] of pairs) for (const [a,b] of [[old,current],[current,old]]) {
    const rule = '.entry{height:20px;background:var(--'+b+')}';
    const panel = create(':root{--'+a+':#8c4de1}'+rule,{className:'entry'});
    const fill = n => panel.paint(n)[1][0][5] & 0xffffff;
    assert.equal(fill(0),0x8c4de1,a);
    const sheet=panel.document.head.childNodes[0];
    sheet.textContent += '.entry{--'+b+':#1642b0;--'+a+':#123456}';
    assert.equal(fill(1),0x1642b0,b);
    sheet.textContent = '.entry{--'+a+':#108066}'+rule;
    assert.equal(fill(2),0x108066,'local '+b);
    sheet.textContent = ':root{--'+a+':#a1b2c3}'+rule;
    assert.equal(fill(3),0xa1b2c3,'restored '+a);
  }
});

test('shared control roles match theme selectors without mutating class lists or public queries', () => {
  const engine=runInNewContext(source(matcher)+'\ncreateSelectorEngine');
  const root={nodeType:1,tagName:'BODY'};
  const control={nodeType:1,parentNode:root,tagName:'DIV',className:'bp-menu-item live'};
  root.childNodes=[control];
  const start=styles=>engine(()=>root,()=>null,()=>false,styles);
  const style=start(true), dom=start(false);
  const checks=[
    ['bp-menu-item','item'], ['bp-menu-separator','separator'], ['bp-dialog','modal'],
    ['bp-dialog-title','title'], ['bp-dialog-footer','footer'], ['bp-notice-action','button'],
    ['bd-switch','switch'], ['bd-setting-note','description'], ['bp-tab-selected','selected'],
    ['bd-button','button'],['bd-button-filled','lookFilled'],['bd-button-outlined','lookOutlined'],
    ['bd-button-link','lookLink'],['bd-button-blank','lookBlank'],['bd-button-color-brand','colorBrand'],
    ['bd-button-color-red','colorRed'],['bd-button-color-green','colorGreen'],
    ['bd-button-color-yellow','colorYellow'],['bd-button-color-primary','colorPrimary'],
    ['bd-button-color-white','colorWhite'],['bd-button-color-transparent','colorTransparent'],
    ['bd-button-small','sizeSmall'],['bd-button-medium','sizeMedium'],['bd-button-large','sizeLarge'],
    ['bd-button-tiny','sizeTiny'],['bd-button-icon','sizeIcon'],['bd-setting-name','label'],
    ['bd-setting-selected','selected'],['bp-field-selected','selected'],['bd-setting-range','slider'],
    ['bd-checkbox','checkbox'],['bd-radio-option','option'],['bd-settings-title','title'],
    ['bd-setting-disabled','disabled'],['bd-notice-button','button'],['bd-notice-close','closeButton'],
    ['bd-notice-content','content'],['bd-spinner','spinner'],['bp-dialog-body','content'],
    ['bp-field-note','description'],['bp-notice-close','closeButton'],['bp-tabs','tabBar'],
    ['bp-menu-search','searchBar'],['bp-tab','item'],['bp-input-button','button']
  ];
  const rules=checks.map(([,role])=>style.compile('.'+role+'__ab123'));
  const index=style.index([...rules,...Array.from({length:70},(_,i)=>style.compile('.other'+i))]);
  for (const [i,[name,role]] of checks.entries()) {
    control.className=name+' own';
    for(const sel of ['.'+role+'__ab123','[class^="'+role+'_"]','[class*="'+role+'__"]']) {
      assert.equal(style.query(sel)(control),true,sel);
      assert.equal(dom.query(sel)(control),false,sel);
    }
    assert.equal(index(control).includes(rules[i]),true,name);
    assert.equal(control.className,name+' own');
    control.className='own '+name;
    assert.equal(style.query('[class^="'+role+'_"]')(control),false);
    assert.equal(style.query('[class*="'+role+'_"]')(control),true);
    control.className='own';
    assert.equal(index(control).includes(rules[i]),false);
  }
  control.className='bd-button bd-button-filled bd-button-color-brand';
  const branded='.button_abc123.lookFilled_abc123.colorBrand_abc123';
  assert.equal(style.query(branded)(control), true);
  assert.equal(dom.query(branded)(control), false);
  assert.equal(style.query('#app-mount '+branded)(control), true);
  control.className='bd-button bd-button-outlined bd-button-color-brand';
  assert.equal(style.query(branded)(control), false);
  assert.equal(style.query('[class*="lookOutlined_"]')(control), true);
  assert.equal(style.query('[class^="lookOutlined_"]')(control), false);
  control.className='bp-field-entry';
  for (const tag of ['INPUT','TEXTAREA','BUTTON']) {
    control.tagName=tag;
    assert.equal(style.query('.input__abcde')(control),tag!=='BUTTON');
  }
  control.className='item__312ab';
  assert.equal(style.query('.item__ab123')(control),false,'unrelated original hashes stay distinct');
});

test('flex children inherit wrapping in cascade order and grow the enclosing button', () => {
  const paint = css => {
    const label={tagName:'TIME', textContent:'A long label in a small panel', childNodes:[]};
    return create('button{display:flex;width:120px;padding:4px;'+css+'}',{tagName:'BUTTON'},[label],
      ()=>null,(text,width,size,mono,bold,intrinsic)=>intrinsic ? 200 : 46).paint(0);
  };
  const wrapped=paint('white-space:nowrap;text-wrap:wrap');
  assert.equal(wrapped[0],54);
  assert.equal(wrapped[1].find(op=>op[0]===1)[12],1);
  for (const other of ['text-wrap:wrap;white-space:nowrap','white-space:nowrap!important;text-wrap:wrap',
                       'text-wrap-mode:nowrap']) {
    const compact=paint(other);
    assert.ok(compact[0]<54);
    assert.equal(compact[1].find(op=>op[0]===1)[12],0);
  }
});

test('logical and physical panel edges use the same cascade slots and keep their axes', () => {
  const box = create('.tile{margin:3px;margin-block-start:6px;margin-inline:8px 10px;'+
    'margin-right:1px;padding:2px;padding-inline-end:12px!important;padding-block:4px 5px;'+
    'padding-block-start:7px;padding-inline-start:var(--start);--start:9px;'+
    'font-size:10px;line-height:2;text-align:end}', {
    className:'tile',textContent:'Panel',style:{marginInlineStart:'5px',paddingRight:'15px'}
  }).paint(0);
  const op=box[1].find(row=>row[0]===1);
  assert.deepEqual([op[1],op[2],op[3],op[4],op[10]], [14,13,293,20,2]);
  assert.equal(box[0],41);
});

test('line-height inherits a factor or a resolved length and normal starts a new line box', () => {
  const paint=(height,extra='')=>{
    const child={tagName:'DIV',className:'label',childNodes:[],textContent:'Hello'};
    const [h,ops]=create('.group{font-size:16px;text-align:end;line-height:'+height+'}'+
      '.label{font-size:12px;text-align:start;'+extra+'}',{className:'group'},[child]).paint(0);
    const op=ops.find(x=>x[0]===1);
    assert.equal(op[10],0);
    assert.equal(op[4],h);
    return h;
  };
  assert.equal(paint('2'),24);
  assert.equal(paint('150%'),24);
  assert.equal(paint('1.5em'),24);
  assert.equal(paint('2em'),32);
  assert.equal(paint('24px','line-height:normal'),16);
  assert.equal(paint('normal','--leading:1.5;line-height:var(--leading)'),18);
});

test('capitalization and intrinsic text measurement use the same string without mutating the original', () => {
  const sample="élan vital — we're re-opening now", expected="Élan Vital — We're Re-Opening Now";
  const child={tagName:'SPAN',textContent:sample,childNodes:[]};
  const seen=[];
  const ui=create('.box{display:flex;width:fit-content;text-transform:capitalize}',{className:'box'},[child],()=>null,
    (text,width,size,mono,bold,intrinsic)=>{if(intrinsic) seen.push(text);return intrinsic ? Math.min(width,text.length*6) : 16;});
  const label=()=>ui.paint(0)[1].find(x=>x[0]===1)[6];
  assert.equal(label(),expected);
  assert.ok(seen.includes(expected));
  assert.ok(!seen.includes(sample));
  assert.equal(child.textContent,sample);
  child.style={textTransform:'none'};
  assert.equal(label(),sample);
  child.style={textTransform:'uppercase'};
  assert.equal(label(),sample.toUpperCase());
});

test('nested SVG groups inherit fill and fill rules without constructing a second viewport', () => {
  const shape = (tagName, props = {}, ...childNodes) => {
    const node = {tagName, props, childNodes};
    for (const child of childNodes) child.parentNode = node;
    return node;
  };
  const first=shape('G', {fill:'none', fillRule:'evenodd'},
    shape('PATH', {fill:'currentColor', d:'M2 2H18V18H2Z'}),
    shape('RECT', {width:20, height:20}),
    shape('G', {fill:'#3399ee', opacity:0.5},
      shape('PATH', {d:'M0 0H3V3Z'})));
  const second=shape('G', {fill:'#338822', opacity:0.5},
    shape('CIRCLE', {cx:7,cy:8,r:4}), shape('RECT', {x:2,y:2,width:4,height:4}));
  const host = create('', {tagName:'SVG', props:{viewBox:'0 0 20 20',width:40,height:40},
    style:{color:'#aabbcc'}}, [first,second], () => null);
  const ops = host.paint(0)[1];
  assert.deepEqual(Array.from(ops, r=>r[0]), [2,2,4,2,2,5]);
  assert.deepEqual(Array.from(ops[0].slice(1,6)),[0,0,40,40,0xffaabbcc]);
  assert.equal(ops[0][12],1);
  assert.equal(ops[1][5],0x803399ee);
  assert.equal(ops[1][12],1);
  assert.equal(ops[2][1],128);
  // Geometry is in viewBox units. Project it through the same viewport
  // as paths and assert the original on-screen bounds as well.
  const projected = op => {
    assert.deepEqual(Array.from(op.slice(1,5)), [0,0,40,40]);
    assert.deepEqual(Array.from(op.slice(7,11)), [0,0,20,20]);
    const [,x,y,w,h] = op[6];
    const scale = Math.min(op[3]/op[9], op[4]/op[10]);
    return [op[1]+(x-op[7])*scale, op[2]+(y-op[8])*scale, w*scale, h*scale, op[5]];
  };
  assert.deepEqual(Array.from(ops[3][6]), [1,3,4,8,8]);
  assert.deepEqual(Array.from(ops[4][6]), [3,2,2,4,4,0]);
  assert.deepEqual(projected(ops[3]), [6,8,16,16,0xff338822]);
  assert.deepEqual(projected(ops[4]), [4,4,8,8,0xff338822]);
});

test('SVG stroke inherits the declaring variable, current color and one composite opacity', () => {
  const children = [
    {tagName:'PATH', props:{d:'M4 4H16V16H4Z', opacity:0.5},
      style:{'--weight':'10',color:'#334455',strokeLinejoin:'bevel'}},
    {tagName:'LINE', props:{x1:2,y1:8,x2:18,y2:8,strokeLinecap:'square'}},
    {tagName:'POLYLINE', props:{points:'0,0 5,5 6,1',fill:'none'}},
    {tagName:'LINE', props:{strokeWidth:129}},
    {tagName:'POLYGON', props:{points:'1,2 M3 4 5',stroke:'none'}}
  ];
  const host = create('', {tagName:'SVG',props:{viewBox:'0 0 20 20',width:40,height:40,fill:'#223344',
    stroke:'currentColor',strokeWidth:'var(--weight)',strokeLinecap:'round'},
    style:{'--weight':'2',color:'#884422'}}, children, () => null);
  const ops = host.paint(0)[1];
  assert.deepEqual(Array.from(ops, op=>op[0]), [4,2,5,2,2]);
  assert.equal(ops[0][1],128);
  assert.equal(ops[1][5],0xff223344);
  assert.deepEqual(Array.from(ops[1].slice(13)),[2,0xff334455,1,2]);
  assert.deepEqual(Array.from(ops[3][6]),[2,2,8,18,8]);
  assert.deepEqual(Array.from(ops[3].slice(13)),[2,0xff884422,2,0]);
  assert.equal(ops[4][6],'M0,0 5,5 6,1');
  assert.equal(ops[4][5],0);
});

test('fixed flex items follow main-axis alignment and text respects its content box', () => {
  const positions = mode => {
    const style = '.row{display:flex;width:100px;gap:4px;padding:0 8px;justify-content:' + mode + '}' +
      '.row button{width:20px;height:20px}';
    const child = () => ({tagName:'BUTTON', textContent:'x', childNodes:[]});
    return Array.from(create(style, {className:'row'}, [child(), child()]).paint(0)[1], op => op[1]);
  };
  assert.deepEqual(positions('flex-start'), [8,32]);
  assert.deepEqual(positions('flex-end'), [48,72]);
  assert.deepEqual(positions('center'), [28,52]);
  assert.deepEqual(positions('space-between'), [8,72]);
  assert.deepEqual(positions('space-around'), [18,62]);
  const padded = create('button{padding:3px 9px 5px 11px;height:40px}',
    {tagName:'BUTTON',textContent:'Option'}).paint(0);
  assert.deepEqual(Array.from(padded[1][0].slice(1,5)), [11,3,300,32]);
  const button = {tagName:'BUTTON', textContent:'child', childNodes:[], onClick() {}};
  assert.equal(create('', { inert:true }, [button]).paint(0)[2].length, 0);
});

test('order moves flex and grid boxes without changing the DOM or keyboard sequence', () => {
  for (const layout of ['display:flex','display:inline-flex','display:grid;grid-template-columns:repeat(3,24px)',
      'display:inline-grid;grid-template-columns:repeat(3,24px)']) {
    const clicks=[];
    const nodes=['One','Two','Three'].map(label=>({tagName:'BUTTON',className:label,isConnected:true,
      textContent:label,childNodes:[],props:{'aria-label':label,onClick(){clicks.push(label);}}}));
    const css='.actions{width:78px;gap:3px;cursor:default;'+layout+'}button{width:24px;height:20px}'+
      '.One{order:+2}.Two,.Three{order:-1}.Three{cursor:pointer}';
    const scene=create(css,{className:'actions'},nodes,()=>0);
    const [,ops,hits]=scene.paint(0);
    assert.deepEqual(Array.from(ops,op=>op[1]),[0,27,54],layout);
    assert.deepEqual(Array.from(hits,h=>[h[6],h[0],h[10]]),[['Two',0,0],['Three',27,1],['One',54,0]],layout);
    assert.deepEqual(nodes.map(n=>n.textContent),['One','Two','Three']);
    for (const original of nodes) {
      scene.key('Tab');
      assert.equal(scene.document.activeElement,original);
    }
    for (const x of [4,31,59]) scene.click(x,10);
    assert.deepEqual(clicks,['Two','Three','One']);
    scene.document.head.childNodes[0].textContent=css.replace('order:+2','order:-2');
    assert.deepEqual(Array.from(scene.paint(1)[2],h=>h[6]),['One','Two','Three']);
  }
});

test('reversed flex main axes retain physical insets and pointer locations, including wrapped rows', () => {
  const positions=(rules,extra='')=>{
    const nodes=['A','B','C'].map(label=>({tagName:'BUTTON',className:label,isConnected:true,
      childNodes:[],props:{'aria-label':label,onClick(){}}}));
    const scene=create('.items{display:flex;width:90px;height:76px;gap:3px;padding:4px 5px;'+rules+
      '}button{width:18px;height:16px}'+extra,{className:'items'},nodes,()=>0);
    return Array.from(scene.paint(0)[2],h=>[h[6],h[0],h[1]]);
  };
  assert.deepEqual(positions('flex-direction:row-reverse'),[['A',67,4],['B',46,4],['C',25,4]]);
  assert.deepEqual(positions('flex-direction:row-reverse;justify-content:start'),[['A',47,4],['B',26,4],['C',5,4]]);
  assert.deepEqual(positions('flex-direction:column-reverse'),[['A',5,56],['B',5,37],['C',5,18]]);
  assert.deepEqual(positions('flex-direction:column-reverse;justify-content:flex-end','.B{position:relative;top:2px}'),
    [['A',5,42],['B',5,25],['C',5,4]]);
  assert.deepEqual(positions('flex-direction:row-reverse;flex-wrap:wrap;width:52px;height:auto'),
    [['A',29,4],['B',8,4],['C',29,23]]);
  assert.deepEqual(positions('flex-direction:row-reverse','.A{flex-grow:1}.B{order:-1}'),
    [['B',67,4],['A',26,4],['C',5,4]]);
});

test('explicit content boxes add border and padding once to native layout and hit bounds', () => {
  const click=()=>{};
  const base='.sample{padding:2px 4px;border:1px solid #abc;width:40px;height:18px}';
  function size(css) {
    const [,ops,hits]=create(base+'.sample{'+css+'}',{className:'sample',onClick:click}).paint(0);
    const [x,y,r,b]=hits[0];
    assert.deepEqual(Array.from(ops.find(op=>op[0]===7).slice(1,5)),[x,y,r-x,b-y]);
    return [r-x,b-y];
  }
  assert.deepEqual(size(''),[40,18]);
  assert.deepEqual(size('box-sizing:border-box'),[40,18]);
  assert.deepEqual(size('box-sizing:content-box'),[50,24]);
  assert.deepEqual(size('box-sizing:content-box;max-width:25px;min-height:28px'),[35,34]);
  assert.deepEqual(size('box-sizing:content-box;width:0;height:0'),[10,6]);
  assert.deepEqual(size('box-sizing:content-box;width:50%;height:12px'),[170,18]);
  assert.deepEqual(size('box-sizing:content-box;width:auto'),[320,24]);
});

test('flex allocation and intrinsic grid tracks include content-box insets, including stretched cells', () => {
  const measure=(layout,first='',second='')=>{
    const child=label=>({tagName:'BUTTON',className:label,isConnected:true,childNodes:[],
      props:{'aria-label':label,onClick(){}}});
    const css='.group{width:120px;gap:4px;'+layout+'}button{height:20px;width:30px}'+
      '.a{box-sizing:content-box;padding:2px 5px;border:1px solid #abc;'+first+'}.b{'+second+'}';
    const scene=create(css,{className:'group'},[child('a'),child('b')],()=>0);
    return Array.from(scene.paint(0)[2],h=>Array.from(h.slice(0,4)));
  };
  assert.deepEqual(measure('display:flex'),[[0,0,42,26],[46,0,76,20]]);
  assert.deepEqual(measure('display:flex','flex:0 0 20px'),[[0,0,32,26],[36,0,66,20]]);
  assert.deepEqual(measure('display:flex','flex:1 1 0;max-width:44px'),[[0,0,56,26],[60,0,90,20]]);
  assert.deepEqual(measure('display:grid;grid-template-columns:max-content 1fr'),
    [[0,0,42,26],[46,0,76,20]]);
  assert.deepEqual(measure('display:grid;grid-template-columns:40px 1fr',
    'width:auto;height:auto;max-height:9px','height:28px'),[[0,0,40,15],[44,0,74,28]]);
  assert.deepEqual(measure('display:flex;height:80px;box-sizing:content-box;padding:10px',
    'height:50%'),[[10,10,52,56],[56,10,86,30]]);
});

test('nested translucent groups cover child overflow and untouched siblings stay outside the copy', () => {
  const square = (left, top) => ({ tagName:'DIV', childNodes:[],
    style:{ position:'absolute', left:left+'px', top:top+'px', width:'10px', height:'10px', background:'#123456' } });
  const inner = {tagName:'DIV',style:{opacity:'0.5',height:'12px'},childNodes:[square(80,2),square(104,24)]};
  const panel = create('', {style:{opacity:'0.75'}}, [inner, square(0,40)]);
  const ops = panel.paint(0)[1];
  assert.deepEqual(Array.from(ops[0]), [4,191,0,2,114,50,6]);
  assert.deepEqual(Array.from(ops[1]), [4,128,80,2,114,34,4]);
  assert.equal(ops[ops[1][6]][0], 5);
  assert.equal(ops[ops[0][6]][0], 5);
});

test('auto grid cells stretch on the block axis and the new area accepts clicks', () => {
  const clicks=[];
  const child=i=>({tagName:'BUTTON',props:{onClick:()=>clicks.push(i)}, textContent:String(i), childNodes:[]});
  const css='.grid{display:grid;grid-template-columns:1fr 1fr 1fr 1fr;width:320px}'+
    '.grid button{min-height:32px}.grid button:nth-child(2){height:58px}'+
    '.grid button:nth-child(3){align-self:center}.grid button:nth-child(4){max-height:40px}';
  const host=create(css,{className:'grid'},[0,1,2,3].map(child));
  const [height,ops]=host.paint(0);
  assert.equal(height,58);
  assert.deepEqual(Array.from(ops,op=>[op[2],op[4]]),[[0,58],[0,58],[13,32],[0,40]]);
  host.click(41,49);
  host.click(205,55);
  host.click(284,45);
  assert.deepEqual(clicks,[0]);
});

test('responsive grid keeps fractional widths, logical gaps and stable fallback order', () => {
  function boxes(tracks) {
    const css = '.rows{display:grid;width:310px;gap:6px 10px;padding-inline:5px;grid-template-columns:' +
      tracks + '}.rows button{height:24px}';
    const buttons = Array.from({length:3}, (_, i) => ({tagName:'BUTTON',textContent:String(i),childNodes:[]}));
    return Array.from(create(css,{className:'rows'},buttons).paint(0)[1], op => Array.from(op.slice(1,5)));
  }
  assert.deepEqual(boxes('repeat(auto-fit, minmax(140px, 1fr))'), [[5,0,145,24],[160,0,145,24],[5,30,145,24]]);
  assert.deepEqual(boxes('95px 1fr'), [[5,0,95,24],[110,0,195,24],[5,30,95,24]]);
  assert.deepEqual(boxes('repeat(2, 45px) 1fr'), [[5,0,45,24],[60,0,45,24],[115,0,190,24]]);
  assert.deepEqual(boxes('1fr repeat(2, 20px)'), [[5,0,240,24],[255,0,20,24],[285,0,20,24]]);
  assert.deepEqual(boxes('repeat(2, minmax(45px, 1fr)) 80px'), [[5,0,100,24],[115,0,100,24],[225,0,80,24]]);
  assert.deepEqual(boxes('repeat(99, 10px) 1fr'), [[5,0,300,24],[5,30,300,24],[5,60,300,24]]);
  assert.deepEqual(boxes('repeat(9999, 1fr)'), [[5,0,300,24],[5,30,300,24],[5,60,300,24]]);
});

test('text actions select a live context-enabled draft and do not arm other clicks', () => {
  for (const mode of ['direct', 'closed', 'replaced', 'readonly', 'plain', 'unrelated']) {
    const field = { tagName: 'TEXTAREA', isConnected: true, childNodes: [],
      props: { value: 'One two', readOnly: mode === 'readonly', maxLength: 2000,
        onContextMenu: mode === 'plain' ? undefined : () => {} },
      style: { width: '150px', height: '32px' } };
    const button = { tagName: 'BUTTON', isConnected: true, childNodes: [],
      style: { width: '150px', height: '32px' }, props: { onClick(event) {
        if (mode === 'closed') field.isConnected = false;
        if (mode !== 'unrelated') event.bpTextActions = mode === 'replaced' ? { ...field } : field;
      } } };
    const dialog = { tagName: 'DIV', childNodes: [button, field], contains: n => n === field || n === button };
    field.parentNode = button.parentNode = dialog;
    const document = { bpDialog: dialog, body: { tagName: 'BODY', childNodes: [] },
      head: { childNodes: [] }, bpEditorPreview: { field } };
    const panel = runInNewContext(source(layout), { document, window: { innerWidth: 800, innerHeight: 600 } },
      { timeout: 1000 })(() => null);
    panel.paint(320, false, '', 0, false, undefined, 180);
    const request = panel.event(5, 5, 'click');
    if (mode === 'direct') {
      assert.equal(request[3], 2 | 4 | 8);
      assert.equal(document.activeElement, field);
      button.props.onClick = () => {};
      assert.equal(panel.event(5, 5, 'click'), true);
      assert.equal(panel.event(5, 40, 'click')[3], 2 | 4);
    } else assert.equal(Array.isArray(request), false, mode);
  }
});

test('native selection requests distinguish ordinary fields, bound drafts and nontext controls', () => {
  for (const [type, bind, expected] of [
    ['text', false, 1], ['textarea', true, 2], ['text', true, 2],
    ['number', true, 0], ['hotkey', true, 0]
  ]) {
    const node = { tagName: type === 'textarea' ? 'TEXTAREA' : 'INPUT', childNodes: [], isConnected: true,
      props: { type, value: '12', maxLength: 10 }, style: { height: '32px', width: '200px' } };
    const dialog = { tagName: 'DIV', childNodes: [node], contains: n => node === n };
    node.parentNode = dialog;
    const ranges = [], drafts = [];
    const document = {
      bpDialog: dialog, body: { tagName: 'BODY', childNodes: [] }, head: { childNodes: [] },
      bpFieldSelection: (...args) => { ranges.push(args); return true; },
      getSelection: () => ({ anchorNode: node }),
      bpEditorPreview: { field: bind ? node : {}, update: text => { drafts.push(text); return true; } }
    };
    const panel = runInNewContext(source(layout), { document, window: { innerWidth: 800, innerHeight: 600 } },
      { timeout: 1000 })(() => null);
    panel.paint(320, false, '', 0, false, undefined, 180);
    const request = panel.event(5, 5, 'click');
    assert.equal(request[3], expected, type);
    if (!expected) continue;
    panel.event('abc', 1, 'selection', request[0], 2);
    assert.deepEqual(ranges[0], [node, 1, 'b', request[0]]);
    assert.deepEqual(drafts, bind ? ['abc'] : []);
    const length = drafts.length;
    node.isConnected = false;
    panel.event('unavailable', 0, 'selection', request[0], 3);
    assert.equal(ranges.at(-1)[0], null);
    assert.ok(drafts.slice(length).every(t => t === undefined));
  }
});

test('native date and time requests preserve local fields and reject impossible or stale edits', () => {
  const edit = (type, attrs={}) => {
    const events=[];
    const dialog={tagName:'DIV', contains(node){return this.childNodes.includes(node);}};
    const node={tagName:'INPUT', parentNode:dialog, isConnected:true, childNodes:[],
      props:{type,...attrs, onInput:e=>events.push([e.type,e.currentTarget.value]),
        onChange:e=>events.push([e.type,e.target.valueAsNumber,e.target.valueAsDate?.toISOString()??null])},
      style:{width:'230px',height:'36px'}};
    dialog.childNodes=[node];
    const document={bpDialog:dialog,body:{tagName:'BODY',childNodes:[]},head:{childNodes:[]}};
    const panel=runInNewContext(source(layout),{document,window:{innerWidth:800,innerHeight:600}},
      {timeout:1000})(()=>null);
    panel.paint(320,false,'',0,false,undefined,180);
    const request=panel.event(5,5,'click');
    return {request,node,events,apply:value=>panel.event(value,0,'edit',request[0])};
  };
  const when=edit('datetime-local',{required:true,min:'2028-02-28T10:30',max:'2028-03-01T09:00',step:300});
  assert.deepEqual(Array.from(when.request.slice(5)),[3,0,1]);
  for (const bad of ['','2027-02-29T11:00','2028-02-30T11:00','2028-02-29T24:00','2028-02-29T11:60',
                     '2028-02-29T13:55Z','2028-02-28T10:25','2028-03-01T09:05','2028-02-28T10:32']) {
    assert.equal(when.apply(bad),false,bad);
  }
  assert.deepEqual(when.events,[]);
  assert.equal(when.apply('2028-02-29T17:35'),true);
  assert.deepEqual(when.events,[['input','2028-02-29T17:35'],['change',Date.UTC(2028,1,29,17,35),null]]);
  const day=edit('date',{defaultValue:'2024-02-28'});
  assert.deepEqual(Array.from(day.request.slice(5)),[1,0,0]);
  assert.equal(day.apply('2024-02-30'),false);
  assert.equal(day.apply('2024-02-29'),true);
  assert.deepEqual(day.events.at(-1),['change',Date.UTC(2024,1,29),'2024-02-29T00:00:00.000Z']);
  const time=edit('time',{min:'22:00',max:'03:00',step:1});
  assert.deepEqual(Array.from(time.request.slice(5)),[2,1,0]);
  assert.equal(time.apply('12:00'),false);
  assert.equal(time.apply('02:31:06'),true);
  assert.deepEqual(time.events.at(-1),['change',9066000,'1970-01-01T02:31:06.000Z']);
  time.node.isConnected=false;
  assert.equal(time.apply('02:40'),false);
  const clear=edit('date',{defaultValue:'2023-10-29'});
  assert.equal(clear.apply(''),true);
  assert.deepEqual(clear.events.at(-1),['change',NaN,null]);
  const text=edit('datetime-local');
  text.node.props.type='text';
  assert.equal(text.apply('2026-10-10T13:30'),false);
  assert.deepEqual(text.events,[]);
});

test('settings input and picker results belong to one connected control in the current dialog', () => {
  for (const type of ['text', 'textarea', 'file']) {
    const changes = [];
    const dialog = { tagName: 'DIV', childNodes: [], contains(n) { return this.childNodes.includes(n); } };
    const document = { bpDialog: dialog, body: {tagName:'BODY',childNodes:[]}, head: {childNodes:[]} };
    const panel = runInNewContext(source(layout), {document, window: {innerWidth:800,innerHeight:600}},
      {timeout:1000})(() => null);
    const paint = () => panel.paint(320,false,'',0,false,undefined,180);
    function add() {
      const node = { tagName:type==='textarea' ? 'TEXTAREA' : 'INPUT', parentNode:dialog, childNodes:[], isConnected:true,
        props:{type, bpPaths:type==='file', value:'original', maxLength:20, accept:'.png', 'aria-label':'Example',
          onChange:e => changes.push([e.target,e.paths ?? e.target.value])},
        style:{height:'32px', width:'200px', ...(type==='textarea' && {
          fontFamily:'monospace', fontWeight:'bold', fontStyle:'italic', fontSize:'18px', textDecoration:'underline'
        })} };
      dialog.childNodes = [node];
      return node;
    }
    const choose = () => {
      paint();
      const result = panel.event(5,5,'click');
      assert.ok(Array.isArray(result) && result[0] > 0,type);
      if (type === 'file') {
        assert.deepEqual(Array.from(result.slice(1)), [0,0,'.png']);
      } else {
        assert.equal(result.length,5);
        assert.deepEqual(Array.from(result.slice(1,4)), [20,type==='textarea' ? 1 : 0,1]);
        assert.deepEqual(Array.from(result[4]), type==='textarea' ? [18,'monospace',700,1,1] : [16,'',400,0,0]);
      }
      return result[0];
    };
    const value = type === 'file' ? ['selected.png'] : type === 'textarea' ? 'line 1\nline 2' : 'updated';
    const commit = id => panel.event(value,false,type === 'file' ? 'files' : 'edit',id);
    const old = add();
    const previous = choose();
    old.isConnected = false;
    const current = add();
    assert.equal(commit(previous),false);
    const id = choose();
    assert.notEqual(id,previous);
    assert.equal(panel.event('stale',0,'selection',previous), false);
    assert.equal(commit(previous),false);
    if (type === 'file') {
      current.props.bpPaths = false;
      assert.equal(commit(id),false);
      current.props.bpPaths = true;
    }
    current.props.disabled = true;
    assert.equal(commit(id),false);
    current.props.disabled = false;
    document.bpDialog = undefined;
    assert.equal(commit(id),false);
    document.bpDialog = dialog;
    assert.equal(panel.event(value,false,type === 'file' ? 'edit' : 'files',id),false);
    assert.deepEqual(changes,[]);
    assert.equal(commit(id),true);
    assert.deepEqual(changes,[[current,value]]);
  }
});

test('passive feedback uses measured text, isolated roots, theme colors and bounded timers', async () => {
  const timers = new Map();
  const document = {
    head: { childNodes: [] }, body: { childNodes: [] },
    createElement: tag => ({
      tagName: tag.toUpperCase(), childNodes: [], style: {},
      append(child) { child.parentNode = this; this.childNodes.push(child); },
      remove() { this.parentNode.childNodes.splice(this.parentNode.childNodes.indexOf(this), 1); }
    })
  };
  const stacks = [];
  const toast = runInNewContext(source(await file(base + 'toasts.inc')) + '\nshowToast', {
    document,
    toast(_, top, root) { stacks[Number(top)] = root; },
    setTimeout(fn, delay) { timers.set(fn, delay); return fn; },
    clearTimeout(fn) { timers.delete(fn); }
  }, { timeout: 1000 });
  for (let i = 0; i < 9; ++i) toast('Saved' + i, { type: 'success' });
  assert.equal(timers.size, 5);
  assert.equal(stacks[0].childNodes.length, 5);
  assert.equal(stacks[0].childNodes[0].childNodes[1].textContent, 'Saved4');
  toast('Later', { position: 'top', type: 'info', icon: false, timeout: 400 });
  assert.equal(document.body.childNodes.length, 0);
  const measure = (text, width, size, mono, bold, intrinsic) => intrinsic ? text.length * 8 : undefined;
  const panel = runInNewContext(source(layout), { document }, { timeout: 1000 })(undefined, measure);
  const paint = css => panel.paint(320, false, css, 0, false, stacks[1]);
  const [, ops, hits] = paint(':root{--brand:#271994}.bd-toast.toast-info{--toast-bg:var(--brand)}');
  assert.deepEqual([...ops[0]].slice(0, 6), [0, 130, 0, 60, 41, 0xff271994]);
  assert.equal(ops.filter(op => op[0] === 1).length, 1);
  assert.equal(hits.length, 0);
  assert.notEqual(paint('')[1][0][5], 0xff271994);
  for (const [fn, delay] of timers) if (delay === 400) fn();
  assert.equal(stacks[1], null);
  assert.equal(stacks[0].childNodes.length, 5);
  for (const fn of timers.keys()) fn();
  assert.equal(timers.size, 0);
  assert.equal(stacks[0], null);
});

test('responsive panel sizes honor variables, percentages and dimensional math at paint and hit test', () => {
  const sheet = ':root{--space:clamp(4px, 1vw, 16px);--ratio:2}' +
    '.tile{height:max(2rem, min(5vh, 8vw));width:calc(100% - var(--space) * var(--ratio));' +
    'margin:0 calc((1vmin + 4px) / 2);background:#ed3344}';
  const panel = create(sheet, { className: 'tile', onClick() {} });
  const verify = (time, expected) => {
    const [,ops,hits] = panel.paint(time);
    assert.deepEqual([...ops[0]].slice(1,5), expected);
    const [x,y,w,h]=expected;
    assert.deepEqual([...hits[0]].slice(0,4), [x,y,x+w,y+h]);
  };
  verify(0,[6,0,296,40]);
  panel.document.head.childNodes[0].textContent=sheet.replace('--ratio:2','--ratio:3');
  verify(16,[6,0,284,40]);
  const size = width => create('.tile{width:'+width+';height:24px;background:#abc}',
    {className:'tile'}).paint(0)[1][0][3];
  for (const [expr,px] of [['clamp(70px,3px,15px)',70],['calc(12px + 2 * 8px)',28],
    ['calc((12px + 2px) * 8)',112],['max(10vmax, 5rem)',120],['min(12em, 100% - 4px)',192],
    ['calc((30% + 4px) / 2)',50],['calc(100% - var(--spacing, 16px) * 2)',288],
    ['calc(100% - clamp(1px,5vmin,100px))',280]]) assert.equal(size(expr),px,expr);
  for (const bad of ['calc(1px / 0)','calc(2 - 1px)','calc(10px * 2px)','calc(10px*2px/2)',
    'min(4px,2)','calc(1px+2px)','calc(7px) extra','calc(1px / (2 - 2))','clamp(40px, 2px)',
    'calc(3px + var(--bad, 2))','calc((((((((((1px))))))))))','calc(5000px + 2px)',
    'calc(4px / 1vw)','clamp(3,4,5)','min(1px,2px,3px,4px,5px,6px,7px,8px,9px)'])
    assert.equal(size(bad),320,bad);
});

test('malformed shorthands leave the preceding valid sides in force', () => {
  for (const bad of ['margin:0 0 0 0 0','margin:calc(1px) 0 0 0 0',
    'margin-inline:0 0 0','margin-block:0 0 0']) {
    const sheet = '.tile{margin:3px 7px;'+bad+';height:24px;background:#abc}';
    const [,ops] = create(sheet,{className:'tile'}).paint(0);
    assert.deepEqual([...ops[0]].slice(1,5),[7,3,306,24],bad);
  }
});

test('a single panel uses viewport lengths and keeps the hit area local to the surface', () => {
  const panel = create(
    '.tile:not(.sidebar > .tile){position:fixed;right:1rem;bottom:2rem;width:min(40vw,370px);min-height:12vh;background:#fedabc}',
    { className: 'tile', onClick() {} });
  const [height, ops, hits, , , placement] = panel.paint(0);
  assert.equal(height, 96);
  assert.deepEqual([...placement], [370, 814, 672]);
  assert.deepEqual([...ops[0]].slice(1, 5), [0, 0, 370, 96]);
  assert.deepEqual([...hits[0]].slice(0, 4), [0, 0, 370, 96]);
});

test('a matched or unsupported exclusion cannot pull a child out of the document', () => {
  const css = '.tile{height:48px}.tile:not(.sidebar > .tile){height:99px}' +
    '.tile:not(:unsupported){height:83px}.tile:not( ){height:101px}';
  const tile = () => ({ tagName: 'DIV', className: 'tile' });
  assert.equal(create(css, { className: 'sidebar' }, [tile()]).paint(0)[0], 48);
  assert.equal(create(css, { className: 'outside' }, [tile()]).paint(0)[0], 99);
});

test('grouped attributes respect CSS specificity and do not split quoted commas or spaces', () => {
  const props = { id: 'sample', className: 'entry_abc chosen', props: {
    'aria-label': 'Open, menu', 'aria-pressed': false, 'data-count': 3, lang: 'en-US'
  } };
  const css = [
    '.chosen{height:30px}',
    ':where(#sample){height:90px}',
    ':is(#missing,[class^=entry_])[class~=chosen][lang|=en][aria-label="open, menu" i]' +
      '[aria-pressed=false][data-count]:not([disabled],.inactive){height:72px}',
    '.chosen.chosen.chosen.chosen.chosen.chosen.chosen.chosen{height:55px}'
  ];
  const height = rules => create(rules.join(''), props).paint(0)[0];
  assert.equal(height(css.slice(0,2)), 30);
  assert.equal(height(css), 72);
  assert.equal(height([css[0], '[class$="chosen"][aria-label*="en, m"]{height:47px}']), 47);
  for (const selector of ['[aria-label="open, menu" s]', '[class$=""]', '[class^=""]', '[class*=""]',
    '.chosen:not(.inactive,:unsupported)', '.chosen:not(.missing,)', '.chosen:not(> .chosen)',
    '.chosen:is(.chosen,:unknown)', '.chosen:is(.chosen >)', '.chosen:is()'])
    assert.equal(height([css[0], selector+'{height:95px}']), 30, selector);
});

test('a theme recolors real menu surfaces and hover without moving the original target', () => {
  const node = (role, className, children=[], props={}) => {
    const item={nodeType:1,tagName:'DIV',role,className,childNodes:children,...props};
    for (const child of children) child.parentNode=item;
    return item;
  };
  const chosen=[];
  const action=node('menuitem','bp-menu-item',[],{onclick:()=>chosen.push(1),style:{height:'32px'}});
  const separator=node('separator','bp-menu-separator');
  const menu=node('menu','bp-menu',[action,separator]);
  const style={tagName:'STYLE',textContent:':root{--background-floating:#182744;'+
    '--background-modifier-hover:#3863cd;--background-modifier-accent:#ea9766}'};
  const document={popup:menu,head:{childNodes:[style]}};
  const popup=runInNewContext(source(layout),{document,window:{innerWidth:1280,innerHeight:720}})();
  const paint=()=>popup.paint(256,true);
  const fills=ops=>Array.from(ops).filter(op=>op[0]===0).map(op=>op[5]&0xffffff);
  const [,first,boxes]=paint();
  assert.ok(fills(first).includes(0x182744),'menu background');
  assert.ok(fills(first).includes(0xea9766),'separator');
  const [x,y]=boxes[0];
  popup.event(x+2,y+2,'hover');
  const [,second,targets]=paint();
  assert.ok(fills(second).includes(0x3863cd),'hover color');
  assert.deepEqual([...boxes[0]].slice(0,4),[...targets[0]].slice(0,4));
  style.textContent='';
  const originals=fills(paint()[1]);
  for (const n of [0x182744,0xea9766,0x3863cd]) assert.equal(originals.includes(n),false);
  popup.event(0,0,'enter');
  assert.deepEqual(chosen,[1]);
});

test('popup menus isolate nested actions across pointer, keyboard and dismissal', () => {
  const node = (role, children, options={}) => {
    const el={tagName:'DIV',nodeType:1,role,childNodes:children,
      className:role==='menu'?'bp-menu':'bp-menu-item',...options};
    for (const child of children) child.parentNode=el;
    return el;
  };
  const chosen=[];
  const item = (name, children=[], disabled=false) => node('menuitem',children,
    {onclick:()=>chosen.push(name),disabled,style:{height:'36px'}});
  const branch=node('menu',[item('disabled',[],true),item('one'),item('two')]);
  const root=node('menu',[item('parent',[branch]),item('other')]);
  const document={popup:root,head:{childNodes:[]}};
  const ui=runInNewContext(source(layout),{document,window:{innerWidth:1280,innerHeight:720}})();
  const paint=()=>ui.paint(240,true);
  const key=name=>ui.event(0,0,name);
  assert.equal(paint()[2].length,2);
  ui.event(30,24,'hover');
  const open=paint();
  assert.equal(open[5][0],480);
  assert.equal(open[2].length,4);
  const [x,y]=open[2].at(-1);
  ui.event(x+10,y+10,'hover');
  assert.equal(paint()[5][0],480);
  ui.event(x+10,y+10,'click');
  assert.deepEqual(chosen,['two']);
  ui.event(30,62,'hover');
  assert.equal(paint()[5],undefined);
  key('up'); key('right'); key('left');
  assert.equal(paint()[5],undefined);
  key('enter'); key('enter');
  assert.deepEqual(chosen,['two','one']);
  ui.menuViewport.left=true;
  ui.menuViewport.below=96;
  const reversed=paint();
  const [,dx,dy]=reversed[5];
  assert.equal(dx,240);
  assert.ok(dy>0);
  assert.equal(reversed[2][0][0]-dx,open[2][0][0]);
  assert.equal(reversed[2][0][1]-dy,open[2][0][1]);
  const [left,top]=reversed[2].at(-1);
  assert.ok(left<240);
  ui.event(left+6,top+6,'click');
  assert.deepEqual(chosen,['two','one','two']);
  document.popup=node('menu',[item('fresh')]);
  assert.equal(paint()[2].length,1);
  key('enter');
  assert.deepEqual(chosen,['two','one','two']);
});

test('native hover follows branches inside grouped selectors', () => {
  const panel = create('.tile{height:40px}.tile:is(:hover,.active):not([hidden]){height:65px}', {className:'tile'});
  assert.equal(panel.paint(0)[0],40);
  panel.hover(true);
  assert.equal(panel.paint(1)[0],65);
  panel.hover(false);
  assert.equal(panel.paint(2)[0],40);
  const sibling = create('.other{height:40px}.tile:is(:hover,.active){height:65px}', {className:'other'});
  assert.equal(sibling.paint(0)[2].length,0,'a nested hover must not create a hit target on an unrelated element');
});

test('indexed styles and hover candidates agree with a full scan after live mutations', () => {
  let hovered;
  const engine = runInNewContext(source(matcher) + '\ncreateSelectorEngine')(()=>null,()=>null,n=>n===hovered);
  const parent = {className:'container',tagName:'DIV',nodeType:1};
  const item = {tagName:'BUTTON',className:'card card selected',id:'target',nodeType:1,parentNode:parent};
  const selectors = [
    ...Array.from({length:700},(_,i)=>'.irrelevant-'+i+':hover > .other-'+i+':hover'),
    '.container:hover > button.card', 'button', '.card', ':where(.card,.absent)',
    'button:not(.muted)', '[data-index="2"]', '.selected', '.card#target:hover',
    '.card:hover', '.other:hover', ':is(.card:hover, #target)', '.muted:not(:hover)', '*'
  ];
  const rules=selectors.map(s=>engine.compile(s)).sort((a,b)=>a.score-b.score);
  const hovers=rules.flatMap(r=>r.hovers);
  const candidates=engine.index(rules), probes=engine.index(hovers);
  function verify(node) {
    assert.ok(candidates(node).length<20 && probes(node).length<10);
    assert.deepEqual([...candidates(node)].filter(r=>r.test(node)),rules.filter(r=>r.test(node)));
    assert.deepEqual([...probes(node)].filter(fn=>fn(node)),hovers.filter(fn=>fn(node)));
  }
  verify(parent);
  verify(item);
  hovered=parent;
  verify(item);
  hovered=item;
  item['data-index']='2';
  verify(item);
  item.id='new-id';
  item.className='other muted';
  verify(item);
  item.parentNode=null;
  item.tagName='SPAN';
  item.className='card';
  verify(item);
});

test('inspection counts current user selectors and ignores closed, hidden and private content', () => {
    const button={tagName:'BUTTON',nodeType:1,className:'tile'};
    const hidden={tagName:'BUTTON',nodeType:1,hidden:true};
    const body={tagName:'BODY',nodeType:1,childNodes:[button,hidden]};
    button.parentNode=hidden.parentNode=body;
    const document={body,head:{childNodes:[{tagName:'STYLE',textContent:'.tile{height:16px}'}]}};
    const ui=runInNewContext(source(layout),{document,window:{}})();
    const css='.tile,button{height:24px}.unused{height:10px}button:hover{height:25px}';
    const count=()=>Array.from(new Uint16Array(ui.inspect(css)));
    assert.equal(ui.inspect(css),null);
    assert.equal(ui.paint(320,false,css)[0],24);
    Object.defineProperty(button,'textContent',{get(){ throw Error('report read private text'); }});
    assert.deepEqual(count(),[1,1,0,0]);
    ui.event(12,12,'hover');
    assert.deepEqual(count(),[1,1,0,1]);
    button.className='unused';
    assert.deepEqual(count(),[0,1,1,1]);
    assert.equal(ui.inspect(css+' '),null);
    document.bpDialog={tagName:'DIV',nodeType:1,childNodes:[]};
    assert.equal(ui.inspect(css),null);
    delete document.bpDialog;
    assert.deepEqual(count(),[0,1,1,1]);
    ui.prepare('button{height:32px}');
    assert.equal(ui.inspect(css),null);
});

test('large inspection refuses partial counts and leaves the same renderer usable', () => {
    const body={tagName:'BODY',nodeType:1};
    body.childNodes=Array.from({length:65},()=>({tagName:'DIV',nodeType:1,parentNode:body}));
    const document={body,head:{childNodes:[]}};
    const ui=runInNewContext(source(layout),{document,window:{}})();
    const dense='*{height:1px}'.repeat(1024);
    ui.paint(320,false,dense);
    assert.equal(ui.inspect(dense),null);
    const small='div{height:1px}';
    ui.paint(320,false,small);
    assert.deepEqual(Array.from(new Uint16Array(ui.inspect(small))),[65]);
});

test('large theme overrides keep specificity and order, and clearing restores the addon sheet', () => {
  const node={tagName:'BUTTON',nodeType:1,className:'tile active'};
  const body={tagName:'BODY',nodeType:1,childNodes:[node]};
  node.parentNode=body;
  const document={body,head:{childNodes:[{tagName:'STYLE',textContent:'.tile{height:22px}'}]}};
  const ui=runInNewContext(source(layout),{document,window:{}})();
  const fill=Array.from({length:1021},(_,i)=>'.unrelated-'+i+' .other:hover{height:3px}').join('');
  const sheet=fill+'.active{height:37px}.tile{height:43px}button{height:10px}';
  assert.ok(sheet.length>32768);
  assert.equal(ui.paint(320,false,sheet)[0],43);
  node.className='active';
  assert.equal(ui.paint(320,false,sheet)[0],37);
  node.className='tile active';
  assert.equal(ui.paint(320,false,'')[0],22);
  assert.throws(()=>ui.paint(320,false,sheet+'*{height:9px}'),/Too many/);
  assert.equal(ui.paint(320,false,'')[0],22);
});

test('preparing a theme is atomic and addon restyles reuse it without leaking into another panel', () => {
  const style={tagName:'STYLE',textContent:'.tile{height:22px}'};
  const button={tagName:'BUTTON',nodeType:1,className:'tile'};
  const body={tagName:'BODY',nodeType:1,childNodes:[button]};
  button.parentNode=body;
  const document={body,head:{childNodes:[style]}};
  const factory=runInNewContext(source(layout),{document,window:{}});
  const ui=factory(), other=factory();
  const theme='.tile{height:38px}';
  ui.prepare(theme);
  assert.equal(ui.preparedCss,theme);
  assert.equal(other.preparedCss,'');
  assert.equal(ui.paint(320,false,theme)[0],38);
  style.textContent='.tile{height:51px!important}';
  assert.equal(ui.paint(320,false,theme)[0],51);
  assert.throws(()=>ui.prepare(theme.repeat(1025)),/Too many/);
  assert.equal(ui.preparedCss,theme);
  style.textContent='.tile{height:19px}';
  assert.equal(ui.paint(320,false,theme)[0],38);
  assert.equal(other.paint(320,false)[0],19);
  assert.equal(ui.paint(320,false)[0],19);
  assert.equal(ui.preparedCss,'');
});

test('relative selectors anchor each branch, keep specificity and read live state', () => {
  let focus;
  const engine=runInNewContext(source(matcher)+'\ncreateSelectorEngine')(()=>null,()=>focus,()=>false);
  const node=(className,...childNodes)=>{
    const n={className,childNodes,nodeType:1,tagName:'DIV'};
    for (const child of childNodes) child.parentNode=n;
    return n;
  };
  const text={nodeType:3}, icon=node('icon'), button=node('button',icon);
  const row=node('row',node('wrong'),button), next=node('next',node('tail'));
  const group=node('group',row,text,next,node('last'));
  const matches=engine.query('.row:has(> .button > .icon):has(+ .next .tail)');
  assert.ok(matches(row));
  assert.ok(engine.query('.row:has(~ .last)')(row));
  assert.ok(engine.query('.row:has(> .missing, .icon)')(row));
  assert.ok(engine.query('.row:has(.wrong + .button)')(row));
  assert.ok(!engine.query('.row:has(.group .icon)')(row),'ancestor outside row must not satisfy a branch');
  assert.ok(!engine.query('.row:has(+ .last, > .icon)')(row));
  assert.ok(engine.query('.row:not(:has(> .icon))')(row));
  assert.equal(engine.compile('.row:has(.a, #id)').score,1024+1048576);
  assert.equal(engine.compile('.row:where(:has(#id))').score,1024);
  focus=icon;
  assert.ok(engine.query('.group:has(> .row .icon:focus)')(group));
  focus=null;
  assert.ok(!engine.query('.group:has(:focus)')(group));
  button.props={checked:true};
  const checked=engine.query('.row:has(> .button:checked)');
  assert.ok(checked(row));
  button.props.checked=false;
  assert.ok(!checked(row));
  group.childNodes.splice(2,1);
  assert.ok(!matches(row));
  group.childNodes.push(next);
  assert.ok(!matches(row));
  assert.ok(engine.query('.row:has(~ .next > .tail)')(row));
  icon.className='other';
  assert.ok(!engine.query('.row:has(.icon)')(row));
  for (const bad of [':has()',':has(>)',':has(+ ~ .x)',':has(.x,)',':has(:has(.x))',
      ':has(:is(.x, :has(.y)))',':has(.x, ::before)',':has(.x, :unsupported)']) {
    assert.equal(engine.compile(bad),null,bad);
    assert.equal(engine.query('.row:not('+bad+')')(row),false,bad);
  }
  let reads=0;
  const wide=node('wide',...Array.from({length:1500},()=>node('child')));
  for (const item of wide.childNodes) Object.defineProperty(item,'className',{get(){ reads++; return 'child'; }});
  assert.equal(engine.query('.wide:not(:has(.absent))')(wide),false,'do not invert an exhausted query');
  assert.ok(reads>0 && reads<=512);
  reads=0;
  assert.equal(engine.query(':has(.absent).missing')(wide),false);
  assert.equal(reads,0,'cheap subject rejection must happen before subtree traversal');
});

test('a relative hover only captures the matching dependent node and repaints the subject', () => {
  const style='.panel{height:30px}.trigger{width:40px;height:20px}'+
    '.panel:has(> .trigger:hover){height:48px}';
  const ui=create(style,{className:'panel'},[{tagName:'DIV',nodeType:1,className:'trigger',childNodes:[]}]);
  const initial=ui.paint(0);
  assert.equal(initial[0],30);
  assert.equal(initial[2].length,1);
  assert.deepEqual(Array.from(initial[2][0].slice(0,4)),[0,0,40,20]);
  ui.hover(true);
  assert.equal(ui.paint(10)[0],48);
  ui.hover(false);
  assert.equal(ui.paint(20)[0],30);
  const other=create(style,{className:'other'},[{tagName:'DIV',nodeType:1,className:'trigger',childNodes:[]}]);
  assert.equal(other.paint(0)[2].length,0);
  const engine=runInNewContext(source(matcher)+'\ncreateSelectorEngine')(()=>null,()=>null,()=>false);
  const parentNode={childNodes:[]};
  const row={className:'row',nodeType:1,parentNode};
  const next={className:'next',nodeType:1,parentNode};
  parentNode.childNodes=[row,{nodeType:3},next];
  for (const s of ['.row:has(+ .next:hover)', '.row:not(:has(~ .next:hover))',
      '.row:is(:has(+ .next:not(:hover)))']) {
    const [hover]=engine.compile(s).hovers;
    assert.equal(hover(next),true,s);
    assert.equal(hover(row),false,s);
    row.className='unrelated';
    assert.equal(hover(next),false,s);
    row.className='row';
  }
});

test('nested plugin CSS preserves grouping, declaration order and relative child scope', () => {
  const children=()=>[{tagName:'SPAN',nodeType:1,className:'title',childNodes:[]}];
  const height=css=>create(css,{className:'card'},children()).paint(0)[0];
  assert.equal(height('.card{height:20px;&{height:30px}height:35px}'),35);
  assert.equal(height('.card, #unused { > .title{height:28px} } .card>.title{height:18px}'),28);
  assert.equal(height('.card{.title{height:22px}}'),22);
  assert.equal(height('.card:has(> .title:nth-child(1)){& > .title:only-of-type{height:34px}}'),34);
  assert.equal(height('.title{height:15px}.other{.title{height:32px}}'),15);
  assert.equal(height('.title{height:15px}@unknown scope{.title{height:32px}}'),15);
  assert.equal(height('.title{height:15px}.card{&foo, .title{height:32px}}'),15);
  assert.equal(height('.title{height:15px}.card{&:unsupported, .title{height:32px}}'),15);
});

test('element positions use live sibling order, ignoring text and respecting type and direction', () => {
  const engine=runInNewContext(source(matcher)+'\ncreateSelectorEngine')(()=>null,()=>null,()=>false);
  const parentNode={childNodes:[]};
  const nodes=['DIV','SPAN','DIV','BUTTON','DIV','SPAN'].map(tagName=>({tagName,nodeType:1,parentNode}));
  parentNode.childNodes=nodes.flatMap(n=>[{nodeType:3,parentNode},n]);
  const indices=s=>nodes.flatMap((n,i)=>engine.query(s)(n)?[i+1]:[]);
  assert.deepEqual(indices(':nth-child(odd)'),[1,3,5]);
  assert.deepEqual(indices(':nth-last-child(EVEN)'),[1,3,5]);
  assert.deepEqual(indices(':nth-child( 2n + 2 )'),[2,4,6]);
  assert.deepEqual(indices(':nth-last-child(-n+3)'),[4,5,6]);
  assert.deepEqual(indices('div:nth-of-type(+n-1)'),[1,3,5]);
  assert.deepEqual(indices('div:nth-of-type(-2N + 3)'),[1,5]);
  assert.deepEqual(indices(':nth-child(0n+2)'),[2]);
  assert.deepEqual(indices(':nth-child(0)'),[]);
  assert.deepEqual(indices(':nth-last-of-type(2)'),[2,3]);
  assert.deepEqual(indices(':only-of-type'),[4]);
  assert.deepEqual(indices(':first-of-type'),[1,2,4]);
  assert.deepEqual(indices(':last-of-type'),[4,5,6]);
  assert.deepEqual(indices(':not(:nth-child(n + 2))'),[1]);
  const order=engine.compile('div:nth-child(3):nth-of-type(2)');
  engine.beginPass();
  assert.ok(order.test(nodes[2]));
  assert.equal(engine.query(':has(> div:nth-of-type(3))')(parentNode),true);
  parentNode.childNodes.splice(1,1);
  engine.beginPass();
  assert.equal(order.test(nodes[2]),false);
  assert.equal(engine.query(':has(> div:nth-of-type(3))')(parentNode),false);
  for (const formula of ['', '2 n','n-', 'n 1','n+-2','- 2','--3','n+1.2','2n of .x','1000000','1e3']) {
    assert.equal(engine.compile(':not(:nth-child('+formula+'))'),null,formula);
  }
});

test('following-sibling searches reuse work only within one synchronous pass', () => {
  const engine=runInNewContext(source(matcher)+'\ncreateSelectorEngine')(()=>null,()=>null,()=>false);
  const parentNode={childNodes:[]};
  let reads=0, selected=-1;
  const rows=Array.from({length:480},(_,i)=>({
    nodeType:1,parentNode,get className(){reads++;return i===selected ? 'item chosen':'item';}
  }));
  parentNode.childNodes=rows.flatMap(n=>[n,{parentNode,nodeType:3}]).slice(0,455);
  const items=parentNode.childNodes.filter(n=>n.nodeType===1);
  const rule=engine.compile('.item:has(~ .chosen)');
  for (const index of [-1,100,227,0]) {
    selected=index;
    reads=0;
    engine.beginPass();
    for (let i=0;i<items.length;i++) assert.equal(rule.test(items[i]),i<index);
    assert.ok(reads<items.length*4,'one scan per group instead of one per item');
    const find=engine.query('.item:not(:has(~ .chosen))',true);
    for (let i=items.length-1;i>=0;i--) assert.equal(find(items[i]),i>=index);
  }
  parentNode.childNodes=rows;
  reads=0;
  selected=-1;
  const find=engine.query('.item:has(~ .missing)',true);
  assert.ok(rows.every(x=>!find(x)));
  assert.ok(reads<rows.length*4);
  selected=479;
  assert.equal(engine.query('.item:has(~ .chosen)',true)(rows[0]),true);
});

test('common theme branches work on live focus, wrappers and children', () => {
  let focused;
  const engine=runInNewContext(source(matcher)+'\ncreateSelectorEngine')(()=>null,()=>focused,()=>false);
  const make=(className,tagName='DIV',childNodes=[])=>{
    const node={className,tagName,childNodes,nodeType:1};
    for (const c of childNodes) c.parentNode=node;
    return node;
  };
  const field=make('','INPUT'),wrapper=make('wrapper_UcGqzv','DIV',[field]);
  const input=engine.query('.wrapper_UcGqzv:not([data-read-only=true]):has(input:focus,textarea:focus)');
  assert.equal(input(wrapper),false);
  focused=field;
  assert.equal(input(wrapper),true);
  wrapper['data-read-only']='true';
  assert.equal(input(wrapper),false);
  const footer=make('footer_oszuaw'),inner=make('','DIV',[footer]);
  const panel=make('container_dvN-MP','DIV',[inner]);
  const match=engine.query('.container_dvN-MP:has(> div > .footer_oszuaw)');
  assert.equal(match(panel),true);
  inner.childNodes=[];
  assert.equal(match(panel),false);
  assert.equal(engine.query('.base_pog62O:has(> :is(.notice_Q02kKo, .notice_6g5Jai))')(
    make('base_pog62O','DIV',[make('notice_Q02kKo')])),true);
});

test('account aliases inherit without deleting plugin layout from a stylesheet or an inline declaration', () => {
  const host = '[class^="panels_"] { height:8px !important; display:none; --ink:#19ad85; }';
  const row = { tagName:'BUTTON', textContent:'row', childNodes:[], style:{ height:'24px', color:'var(--ink)' } };
  const paint = (css, style) => create(host + css, { slot:'accountPanel', className:'stage', style }, [row]).paint(0);
  for (const panel of [paint('', { height:'120px' }), paint('.stage{height:120px}', {})]) {
    assert.equal(panel[0], 120);
    const glyph = panel[1].find(op => op[0] === 1);
    assert.ok(glyph && glyph.includes(0xff19ad85));
  }
});

test('account roles participate in style matching without changing plugin queries or native geometry', () => {
  const createEngine = runInNewContext(source(matcher) + '\ncreateSelectorEngine');
  const root = { tagName: 'BODY', className: 'theme-dark' };
  const panel = { parentNode: root, slot: 'accountPanel', nodeType: 1, className: '' };
  const control = { parentNode: panel, nodeType: 1, className: 'bp-bar visible' };
  const other = { parentNode: root, nodeType: 1, className: 'bp-barFill' };
  root.childNodes = [panel, other];
  panel.childNodes = [control];
  const init = styles => createEngine(() => root, () => null, () => false, styles);
  const styles = init(true), dom = init(false);
  for (const selector of ['.panels__5e434', '[class^="panels_"]', '[class*="panels__"]', '[class^="PANELS_" i]']) {
    assert.equal(styles.query(selector)(panel), true, selector);
    assert.equal(dom.query(selector)(panel), false, 'unchanged DOM ' + selector);
  }
  for (const selector of ['.panels_1234567', '[class$="panels_"]', '[class*="panel_"]', '[class^="PANELS_"]'])
    assert.equal(styles.query(selector)(panel), false, selector);
  assert.equal(styles.query('#app-mount > .panels_a1B-49 > [class^="bar_"]')(control), true);
  assert.equal(styles.query('[class*="bar_"]')(other), false);
  assert.equal(styles.query('.panels__5e434 ~ .barFill_AbCD12')(other), true);
  assert.equal(dom.query('[class^="bar_"]')(control), false);
  const rule = styles.compile('.panels__5e434');
  const candidates = styles.index([rule, ...Array.from({ length: 75 }, (_, n) => styles.compile('.none' + n))]);
  assert.equal(candidates(panel).includes(rule), true);
  panel.slot = '';
  assert.equal(candidates(panel).includes(rule), false, 'a retired mount is no longer an account panel');
  panel.slot = 'accountPanel';
  assert.equal(candidates(panel).includes(rule), true);
  assert.equal(panel.className, '');
  assert.equal(styles.query('[class^="bar_"]')({ className: 'other bp-bar' }), false);
  assert.equal(styles.query('[class*="bar_"]')({ className: 'other bp-bar' }), true);
  assert.equal(styles.query('[class^="bar_"]')({ className: 'bar_eHAsR2' }), true);
  assert.equal(dom.query('[class^="bar_"]')({ className: 'bar_eHAsR2' }), true);
  assert.equal(styles.query('.panels__5e434')({ parentNode: control, slot: 'accountPanel' }), false);
});

test('sibling selectors follow element order, hover and bounded backtracking', () => {
  let hover;
  const engine = runInNewContext(source(matcher) + '\ncreateSelectorEngine')(()=>null,()=>null,n=>n===hover);
  const parentNode = {childNodes:[]};
  const node = className => ({className,parentNode,nodeType:1});
  const trigger = node('trigger'), row = node('row'), target = node('target');
  const text = {parentNode,nodeType:3};
  parentNode.childNodes = [trigger,text,row,node('gap'),node('row'),target];
  const rule = engine.compile('.trigger:first-child:hover + .row ~ .target:last-child');
  assert.equal(rule.test(target),false);
  assert.equal(rule.hovers[0](trigger),true);
  assert.equal(rule.hovers[0](row),false);
  hover = trigger;
  assert.equal(rule.test(target),true,'try an earlier row when the closest one fails');
  assert.equal(engine.query('.trigger + .target')(target),false);
  parentNode.childNodes.splice(2,1);
  assert.equal(rule.test(target),false);
  parentNode.childNodes = [text,target,text];
  assert.equal(engine.query(':only-child:first-child:last-child')(target),true);
  assert.equal(engine.query(':not(.x + ~ .y)')(target),false);
  parentNode.childNodes = [...Array.from({length:40},()=>node('row')),target];
  assert.equal(engine.query(':not(.missing ~ .row ~ .row ~ .row ~ .target)')(target),false);
});

test('selector ancestor backtracking is bounded and a depleted exclusion cannot match', () => {
  const engine = runInNewContext(source(matcher) + '\ncreateSelectorEngine')(()=>null,()=>null,()=>false);
  const node = (className,parentNode) => ({ className, parentNode, nodeType:1 });
  const ancestor = node('list',node('outer'));
  const target = node('item',node('list',ancestor));
  const match = engine.query('.outer > .list .item');
  assert.ok(match(target));
  ancestor.className='other';
  assert.equal(match(target),false);
  let deep = node('row');
  for (let i=0;i<35;i++) deep=node('row',deep);
  assert.equal(engine.query('.row:not(.missing .row .row .row .row)')(deep),false);
  assert.equal(engine.query(':not('.repeat(8)+'.missing'+')'.repeat(8))(target),false);
  assert.equal(engine.query('.item, :unknown')(target),false);
  const button = {tagName:'BUTTON',props:{disabled:false},className:'',id:''};
  assert.equal(engine.query('[class], [id], [disabled]')(button),false);
  button.props.disabled=true;
  assert.equal(engine.query('button[disabled]:disabled')(button),true);
  button.props.disabled=false;
  assert.equal(engine.query('button:not(:disabled)')(button),true);
});

test('the original managed stylesheet animates row height and only fades on entry', () => {
  const row = { tagName: 'DIV', className: 'vc-spotify-button-row', style: { background: '#ff0000' } };
  const panel = create(player + '\n' + controls, { id: 'vc-spotify-player' }, [row]);
  const start = panel.paint(0)[0];
  panel.hover(true);
  assert.equal(panel.paint(50)[0], start);
  const middle = panel.paint(150);
  const fill = middle[1].find(op => op[0] === 0 && (op[5] & 0xffffff) === 0xff0000);
  // The default CSS ease curve is at 80.24% halfway through the duration.
  assert.ok(Math.abs(fill[4] - 25.68) < 0.05);
  assert.equal(fill[5] >>> 24, 205);
  assert.equal(middle[3], 1);
  const end = panel.paint(250);
  assert.equal(end[0], start + 32);
  assert.equal(end[3], 0);
  panel.hover(false);
  panel.paint(300);
  const leaving = panel.paint(400);
  assert.ok(leaving[0] > start && leaving[0] < end[0]);
  assert.ok(!leaving[1].some(op => (op[5] & 0xffffff) === 0xff0000));
  assert.equal(panel.paint(500)[0], start);
});

test('a delayed transition reverses from its current value and stops on reduced motion', () => {
  const panel = create('div {height:40px;transition:height 400ms linear 50ms} div:hover {height:120px}');
  assert.equal(panel.paint(100)[0], 40);
  panel.hover(true);
  assert.equal(panel.paint(120)[0], 40);
  assert.equal(panel.paint(160)[0], 40);
  for (let i = 0; i < 20; i++) assert.equal(panel.paint(270)[0], 60);
  panel.hover(false);
  assert.equal(panel.paint(270)[0], 60);
  assert.equal(panel.paint(370)[0], 50);
  assert.equal(panel.paint(420)[3], 0);
  panel.hover(true);
  panel.paint(450);
  const snap = panel.paint(500, true);
  assert.equal(snap[0], 120);
  assert.equal(snap[3], 0);
  assert.equal(panel.paint(520)[3], 0);
});

test('the original active button mixes its inherited accent on hover and caches both colors', () => {
  const calls = [];
  const button = { tagName: 'BUTTON', className: 'vc-spotify-button vc-spotify-shuffle-on' };
  const panel = create(player, { id: 'vc-spotify-player' }, [button], value => {
    calls.push(value);
    return value.endsWith('90%)') ? 0x1a1db954 : 0x331db954;
  });
  const tint = time => panel.paint(time)[1].find(op => op[0] === 0 && (op[5] & 0xffffff) === 0x1db954)?.[5];
  assert.equal(tint(0), 0x1a1db954);
  panel.hover(true);
  assert.equal(tint(1), 0x331db954);
  panel.hover(false);
  assert.equal(tint(2), 0x1a1db954);
  assert.deepEqual(calls, ['color-mix(in hsl, #1db954, transparent 90%)', 'color-mix(in hsl, #1db954, transparent 80%)']);
});

test('a link underlines on hover and the original cover filter interpolates', () => {
  const link = create(player, { id: 'vc-spotify-song-title', props: { role: 'link' }, textContent: 'Title' });
  assert.equal(link.paint(0)[1][0][11], 0);
  link.hover(true);
  assert.equal(link.paint(1)[1][0][11], 1);
  const cover = create(player, { tagName: 'IMG', id: 'vc-spotify-album-image',
    style: { height: '40px' }, props: { src: 'betterphoenix:media/cover' } });
  assert.equal(cover.paint(0)[1][0][7], 1);
  cover.hover(true);
  cover.paint(50);
  assert.ok(Math.abs(cover.paint(150)[1][0][7] - 1.1605) < 0.001);
  assert.equal(cover.paint(250)[1][0][7], 1.2);
  cover.hover(false);
  assert.equal(cover.paint(300, true)[1][0][7], 1);
});

test('nested titles inherit, suppress, refresh and disappear without making text a button', () => {
  const child = { tagName: 'SPAN', title: '', textContent: 'Short' };
  const panel = create('', { title: 'Long parent title' }, [child]);
  const before = panel.paint(0);
  assert.equal(before[4], undefined);
  assert.ok(before[2].every(region => !region[5]), 'passive labels should have no tab stop');
  panel.hover(true);
  assert.equal(panel.paint(10)[4], undefined, 'empty title suppresses the parent');
  delete child.title;
  assert.equal(panel.paint(20)[4][4], 'Long parent title');
  child.title = 'Changed & updated';
  assert.equal(panel.paint(30)[4][4], child.title);
  child.title = 'A'.repeat(2000);
  assert.equal(panel.paint(40)[4][4].length, 1024);
  child.hidden = true;
  assert.equal(panel.paint(50)[4], undefined);
  panel.hover(false);
  assert.equal(panel.paint(60)[4], undefined);
});

test('moving within a group sends one enter and leave to the parent', () => {
  const events = [];
  const props = name => ({
    onMouseEnter: e => events.push(name + ':' + e.type),
    onMouseLeave: e => events.push(name + ':' + e.type)
  });
  const panel = create('', { props: props('parent') }, [
    { tagName: 'DIV', textContent: 'First', props: props('one') },
    { tagName: 'DIV', textContent: 'Second', props: props('two') }
  ]);
  panel.paint(0);
  panel.hover(true);
  panel.hover(true);
  panel.hover(true, 32);
  panel.hover(false);
  assert.deepEqual(events, ['parent:mouseenter', 'one:mouseenter', 'one:mouseleave',
    'two:mouseenter', 'two:mouseleave', 'parent:mouseleave']);
});

test('computed channels inherit at the declaring element and cache by resolved value', () => {
  const calls = [];
  const panel = create(
    ':root{--h:120;--tone:var(--h) 100% 50%}' +
    'div{--h:240;height:24px;background:var(--missing,hsl(var(--tone) / 50%))}' +
    'div:hover{--tone:var(--h) 100% 50%}', {}, [], value => {
      calls.push(value);
      return 0x8000ff00;
    });
  for (let i = 0; i < 30; i++) panel.paint(i);
  assert.deepEqual(calls, ['hsl(120 100% 50% / 50%)']);
  panel.hover(true);
  panel.paint(50);
  panel.hover(false);
  panel.paint(60);
  assert.deepEqual(calls, ['hsl(120 100% 50% / 50%)', 'hsl(240 100% 50% / 50%)']);
});

test('invalid channel references cannot expand unboundedly or turn into a different color', () => {
  for (const vars of ['--a:var(--a) var(--a);', '--a:var(--b);--b:var(--a);', '']) {
    const panel = create('div{' + vars + 'height:24px;background:rgb(var(--a) 10 20 30)}');
    assert.equal(panel.paint(0)[1].length, 0);
  }
});

test('absolute inline groups keep the requested padding-box edge after a width or text change', () => {
  const current = { tagName: 'SPAN', textContent: '12', childNodes: [] };
  const group = {
    tagName: 'DIV', style: { position: 'absolute', right: '11px', bottom: '4px' },
    childNodes: [current, { tagName: 'SPAN', nodeType: 3, textContent: '/' },
      { tagName: 'STRONG', textContent: '999', childNodes: [] }]
  };
  const child = style => ({ tagName: 'DIV', style: { position: 'absolute', ...style }, textContent: 'Fixed' });
  const root = { tagName: 'DIV', style: { height: '120px', padding: '12px', position: 'relative' },
    childNodes: [group, child({ top: '5px', left: '4px', right: '8px' }),
      child({ top: '30px', width: '90px', right: '3px' })] };
  const document = { body: { tagName: 'BODY', childNodes: [root] }, head: { childNodes: [] } };
  const measure = (text, width, size, mono, bold, intrinsic) => intrinsic ? text.length * 8 : undefined;
  const panel = runInNewContext(source(layout), { document }, { timeout: 1000 })(undefined, measure);
  const paint = width => Array.from(panel.paint(width, false, '', 0, false)[1], op =>
    [op[1], op[2] + op[4], op[3], op[6]]);
  const wide = paint(320);
  assert.deepEqual(wide.slice(0, 3), [[261, 116, 16, '12'], [277, 116, 8, '/'], [285, 116, 24, '999']]);
  assert.equal(wide[3][0], 4);
  assert.equal(wide[3][2], 308);
  assert.equal(wide[4][0], 227);
  assert.equal(wide[4][2], 90);
  current.textContent = '4';
  assert.deepEqual(paint(180).slice(0, 3), [[129, 116, 8, '4'], [137, 116, 8, '/'], [145, 116, 24, '999']]);
});

test('nested inline labels share a line and wrap as a group', () => {
  const row = {
    tagName: 'LI',
    childNodes: [
      { tagName: 'SPAN', childNodes: [{ tagName: 'CODE', textContent: 'Example', childNodes: [] }] },
      { tagName: 'SPAN', nodeType: 3, textContent: ' → ' },
      { tagName: 'TIME', style: { display: 'inline-block' }, textContent: '12:00', childNodes: [] }
    ]
  };
  const document = { body: {tagName:'BODY',childNodes:[row]}, head:{childNodes:[]} };
  const measure = (text, width, size, mono, bold, intrinsic) => intrinsic ? text.length * 8 : undefined;
  const panel = runInNewContext(source(layout), { document }, { timeout: 1000 })(undefined, measure);
  const labels = width => Array.from(panel.paint(width, false, '', 0, false)[1],
    op => [op[1], op[2], op[3], op[6]]);
  assert.deepEqual(labels(320), [[0, 0, 56, 'Example'], [56, 0, 24, ' → '], [80, 0, 40, '12:00']]);
  const narrow = labels(104);
  assert.equal(narrow[2][0], 0);
  assert.ok(narrow[2][1] > 0);
});

test('React text runs use parent alignment and full-width inline siblings wrap without clipping', () => {
  const row = (value, label) => ({
    tagName: 'SPAN', style: { display: 'inline-block', width: '100%', textAlign: 'center',
      fontSize: '12px', textTransform: 'uppercase' },
    childNodes: [value, label].map(textContent => ({ nodeType: 3, tagName: 'SPAN', textContent }))
  });
  const panel = create('', {}, [row('8', ' active'), row('23', ' total')]);
  const [height, ops] = panel.paint(0);
  assert.equal(height, 32);
  assert.deepEqual(Array.from(ops, op => [op[1], op[2], op[3], op[6], op[10]]),
    [[0, 0, 320, '8 ACTIVE', 1], [0, 16, 320, '23 TOTAL', 1]]);
  const action = create('button{display:inline-flex;justify-content:center;text-align:start}',
    { tagName: 'BUTTON', textContent: 'Continue' });
  assert.equal(action.paint(0)[1][0][10], 1);
});

test('table sections share an intrinsic gutter and formatted text uses bounded measurements', () => {
  const node = (tagName, childNodes, style = {}) => ({ tagName, childNodes, style });
  const text = textContent => ({ tagName: 'SPAN', textContent, nodeType: 3 });
  const cell = children => node('TD', children, { width: '100%', paddingLeft: '8px' });
  const line = (number, parts) => node('TR', [
    node('TD', [text(number)], { paddingLeft: '4px', paddingRight: '4px' }),
    cell([node('SPAN', parts.map(value => node('SPAN', value ? [text(value)] : [])))])
  ], { height: '22px' });
  const rows = [line('1', ['a', '', '()']), line('11', ['b'])];
  const code = node('CODE', [node('TABLE', [node('THEAD', [rows[0]]), node('TBODY', [rows[1]])])]);
  const document = { body: node('BODY', [code]), head: node('HEAD', []) };
  let calls = 0;
  const measure = (text, width, size, mono, bold, intrinsic, dialog, advance) => {
    assert.ok(mono && intrinsic && advance);
    calls++;
    return text.length * 8;
  };
  const panel = runInNewContext(source(layout), { document }, { timeout: 1000 })(undefined, measure);
  const labels = () => Array.from(panel.paint(320, false, '', 0, false)[1],
    op => [op[1], op[2], op[3], op[6]]);
  assert.deepEqual(labels(), [[4,0,16,'1'],[32,0,8,'a'],[40,0,16,'()'],[4,22,16,'11'],[32,22,8,'b']]);
  const first = calls;
  assert.equal(first, 1);
  rows[1].childNodes[0].childNodes[0].textContent = '123';
  assert.equal(labels()[1][0], 40);
  assert.equal(calls, first);
});

test('content picks bind to the live input, stay separate from path picks and clear on reset', async () => {
  const dialog = { contains(node) { return this === node.parentNode; } };
  const document = { bpDialog: dialog };
  const calls = [], events = [];
  const node = {
    tagName: 'INPUT', isConnected: true, parentNode: dialog,
    props: { type: 'file', multiple: true, accept: '.png', onChange(event) { events.push(event.target.value); } },
    dispatchEvent(event) { events.push(event.type); }
  };
  let click;
  runInNewContext(source(await file(base + 'file_inputs.inc')), {
    document, Event,
    dom: { installFileClick(handler) { click = handler; } },
    requestFiles(...args) { calls.push(args); },
    localWorkers: () => ({ fileList: rows => rows })
  }, { timeout: 1000 });
  const png = [{name:'local.png'}];
  const choose = () => {
    click(node);
    const [finish, multiple, accept] = calls.shift();
    assert.equal(multiple, true);
    assert.equal(accept, '.png');
    return finish;
  };
  const stale = choose();
  document.bpDialog = {};
  stale(png);
  document.bpDialog = dialog;
  const changed = choose();
  node.props.bpPaths = true;
  changed(png);
  click(node);
  assert.equal(calls.length, 0);
  node.props.bpPaths = false;
  const disabled = choose();
  node.props.disabled = true;
  disabled(png);
  node.props.disabled = false;
  assert.deepEqual(events, []);
  assert.equal(node.files, undefined);
  choose()([]);
  choose()(png);
  assert.deepEqual(events, ['cancel','input','change','C:\\fakepath\\local.png']);
  assert.equal(node.files.length, 1);
  assert.throws(() => {node.value = 'not-a-file';}, /only be cleared/);
  node.value = '';
  assert.equal(node.files.length, 0);
  assert.equal(node.value, '');
  node.props.onInput = () => { node.props.bpPaths = true; };
  choose()(png);
  assert.equal(events.at(-1), 'input');
});

test('translations use one timeline for paint and input, including a shortened reversal', () => {
    const clicks=[];
    const button={tagName:'BUTTON',childNodes:[],props:{onClick:()=>clicks.push(true)},
        style:{width:'40px',height:'20px',background:'#197722',transform:'translateX(-3px)',transition:'100ms transform linear'}};
    const host=create('div{height:100px}',{},[button]);
    const point = (time,x,y,active,reduce=false) => {
        const [,ops,hits,moving]=host.paint(time,reduce);
        assert.deepEqual(Array.from(ops[0].slice(1,3)),[x,y]);
        assert.deepEqual(Array.from(hits.at(-1).slice(0,4)),[x,y,x+40,y+20]);
        assert.equal(moving,active);
    };
    point(0,-3,0,0);
    button.style.transform='translateX(12px)';
    point(10,-3,0,1);
    point(60,4.5,0,1);
    host.click(2,10);
    host.click(43,10);
    assert.deepEqual(clicks,[true]);
    button.style.transform='translateX(-3px)';
    point(60,4.5,0,1);
    point(85,.75,0,1);
    point(110,-3,0,0);
    button.style.transform='translate(50%, 1em)';
    point(120,-3,0,1);
    point(170,8.5,8,1);
    button.style.transform='translateY(50%)';
    point(175,0,10,0,true);
    point(180,0,10,0);
    button.style.transform='rotate(40deg)';
    point(185,0,0,0);
    button.style.transform='none';
    point(190,0,0,0);
});

test('button hover follows both CSS durations and respects reduced motion immediately', () => {
  const panel=create(
    '.surface{height:32px;background-color:#345678;transition:50ms ease-in;transition-property:background-color,color}' +
    '.surface:hover{background-color:#4455cc;transition:.15s ease-out}',
    {className:'surface',tagName:'BUTTON'}
  );
  const sample=(t,reduced=false)=>{
    const frame=panel.paint(t,reduced);
    return [frame[1][0][5]&255,frame[3]];
  };
  assert.deepEqual(sample(0),[120,0]);
  panel.hover(true);
  assert.deepEqual(sample(10),[120,1]);
  assert.deepEqual(sample(85),[178,1]);
  panel.hover(true);
  assert.deepEqual(sample(85),[178,1],'repeated input cannot advance the clock');
  assert.deepEqual(sample(160),[204,0]);
  panel.hover(false);
  assert.deepEqual(sample(175),[204,1]);
  assert.deepEqual(sample(200),[178,1]);
  assert.deepEqual(sample(225),[120,0]);
  panel.hover(true);
  assert.deepEqual(sample(230,true),[204,0]);
  panel.hover(false);
  assert.deepEqual(sample(230,true),[120,0]);
});

test('theme colors interpolate in premultiplied alpha and settle without an idle frame', () => {
    const style={height:'40px',background:'transparent',color:'#112233',transition:'background 200ms linear, color .1s linear'};
    const host=create('',{style,textContent:'body'});
    assert.equal(host.paint(0)[3],0);
    style.background='#dd2244';
    style.color='#335577';
    assert.equal(host.paint(25)[3],1);
    const sample=host.paint(75);
    assert.equal(sample[1][0][5],0x40dd2244);
    assert.equal(sample[1][1][5],0xff223c55);
    assert.equal(sample[3],1);
    assert.equal(host.paint(125)[1][0][5],0x80dd2244);
    assert.equal(host.paint(225)[3],0);
    style.background='#1100aa80';
    host.paint(250);
    assert.equal(host.paint(350)[1][0][5],0xc0991766);
    style.background='transparent';
    const reset=host.paint(375,true);
    assert.equal(reset[3],0);
    assert.equal(reset[1].length,1);
    assert.equal(host.paint(425)[3],0);
});

test('a transitioning SVG paint stays local and follows its original descendants', () => {
    const first={tagName:'PATH',props:{d:'M0 0H12V12Z'}};
    const group={tagName:'G',style:{fill:'#000000',stroke:'#ffff00',transition:'all .2s linear'},childNodes:[first]};
    first.parentNode=group;
    const peer={tagName:'PATH',props:{d:'M0 0V12H12Z'}};
    const host=create('',{tagName:'SVG',props:{viewBox:'0 0 20 20',width:40,height:40,fill:'#778899'}},
        [group,peer],()=>null);
    const sample=(ms,fill,stroke,active)=>{
        const [,ops,,moving]=host.paint(ms);
        assert.equal(ops[0][5],fill);
        assert.equal(ops[0][14],stroke);
        assert.equal(ops[1][5],0xff778899);
        assert.equal(moving,active);
    };
    sample(10,0xff000000,0xffffff00,0);
    group.style.fill='#ffffff';
    group.style.stroke='#ff0000';
    sample(50,0xff000000,0xffffff00,1);
    sample(150,0xff808080,0xffff8000,1);
    sample(250,0xffffffff,0xffff0000,0);
    group.style.fill='none';
    sample(260,0,0xffff0000,0);
});

test('inherited text, currentColor backgrounds and inline vectors settle on the same frame', () => {
    const style={color:'#102030',transition:'color 100ms linear'};
    const child={tagName:'DIV',style:{width:'20px',height:'20px',background:'currentColor',transition:'all .2s linear'},
        childNodes:[]};
    const svg={tagName:'SVG',props:{width:20,height:20,viewBox:'0 0 20 20',fill:'currentColor'},
        childNodes:[{tagName:'PATH',props:{d:'M0 0L20 20Z'},style:{transition:'fill 300ms linear'}}]};
    svg.childNodes[0].parentNode=svg;
    const host=create('',{style},[child,svg],()=>null);
    const sample=(time,ink,active)=>{
        const [,ops,,moving]=host.paint(time);
        assert.deepEqual(Array.from(ops,op=>op[5]),[ink,ink]);
        assert.equal(moving,active);
    };
    sample(0,0xff102030,0);
    style.color='#305070';
    sample(10,0xff102030,1);
    sample(60,0xff203850,1);
    sample(110,0xff305070,0);
    sample(300,0xff305070,0);
});

test('a descendant with a fill transition cannot animate or overwrite its siblings', () => {
    const style={fill:'#d05080'};
    const paths=[{transition:'all .3s linear'},{}].map(style=>({tagName:'PATH',props:{d:'M0 0H4V5Z'},style}));
    const host=create('',{tagName:'SVG',style,props:{width:20,height:20,viewBox:'0 0 20 20'}},paths,()=>null);
    host.paint(0);
    style.fill='#336688';
    const [,ops,,moving]=host.paint(20);
    assert.deepEqual(Array.from(ops,op=>op[5]),[0xff336688,0xff336688]);
    assert.equal(moving,0);
});

test('color transitions include inheriting the normal state and reversing after a pause', () => {
    const child={tagName:'SPAN',style:{transition:'color 200ms linear',color:'#004488'},textContent:'ink',childNodes:[]};
    const host=create('',{style:{color:'#886600'}},[child]);
    const color = t => host.paint(t)[1][0][5];
    assert.equal(color(0),0xff004488);
    delete child.style.color;
    assert.equal(color(15),0xff004488);
    assert.equal(color(115),0xff445544);
    child.style.color='#004488';
    assert.equal(color(115),0xff445544);
    assert.equal(color(165),0xff224d66);
    assert.equal(color(215),0xff004488);
    assert.equal(host.paint(215)[3],0);
});

test('formatted range previews use the shared scale, original formatter and a host tooltip role', () => {
  const changes = [], lookups = [];
  const props = { type: 'range', min: 0, max: 100, value: 37, step: 5, 'aria-valuetext': 'selected 37',
    renderValueHint(value) { lookups.push(value); return 'probe ' + value; },
    onInput(e) { changes.push('input ' + e.currentTarget.valueAsNumber); },
    onChange(e) { changes.push('change ' + e.currentTarget.valueAsNumber); } };
  const ui = create('input{width:200px;height:24px}.tooltipGrey_a9_BcD{color:#fcfccc;background-color:var(--tip)}' +
    'body{--tip:#000000}', { tagName: 'INPUT', props });
  const start = ui.paint(0);
  assert.equal(start[4], undefined);
  assert.equal(start[2][0][12], 1);
  assert.equal(start[2][0][8], 'selected 37');
  assert.deepEqual(lookups, []);
  assert.equal(ui.move(51, 10), true);
  const first = ui.paint(1)[4];
  assert.deepEqual(Array.from(first), [51,0,1,24,'probe 25','top','primary',0,0,0xfffcfccc,0xff000000]);
  const moved = ui.move(143, 10);
  assert.equal(moved[0], 143);
  assert.equal(moved[4], 'probe 70');
  assert.deepEqual(changes, []);
  assert.equal(props.value, 37);
  assert.equal(ui.paint(2)[2][0][8], 'selected 37');
  assert.equal(ui.click(143, 10), true);
  assert.deepEqual(changes, ['input 70', 'change 70']);
  ui.move(-1, -1);
  assert.equal(ui.paint(3)[4], undefined);
});

test('range previews honor markers, missing labels and disabled inputs without firing changes', () => {
  const props = { type: 'range', value: 20, min: -30, max: 70, step: 'any', snapPoints: [-30,20,70],
    renderValueHint: n => n, onChange: () => assert.fail('hover changed the value') };
  const ui = create('input{width:200px;height:24px}', { tagName: 'INPUT', props });
  ui.paint(0);
  ui.move(4, 11);
  assert.equal(ui.paint(1)[4][4], '-30');
  assert.equal(ui.move(110, 11)[4], '20');
  assert.equal(ui.move(197, 11)[4], '70');
  props.renderValueHint = () => { throw Error('plugin formatter failed'); };
  assert.equal(ui.paint(2)[4], undefined);
  assert.deepEqual(Array.from(ui.move(111, 11)), []);
  props.renderValueHint = () => ({ unavailable: true });
  assert.equal(ui.paint(3)[4], undefined);
  props.renderValueHint = n => String(n);
  props.disabled = true;
  assert.equal(ui.paint(4)[4], undefined);
  props.disabled = false;
  props.max = props.min;
  assert.equal(ui.paint(5)[4], undefined);
  delete props.renderValueHint;
  assert.equal(ui.paint(6)[2][0][12], 0);
  assert.equal(ui.move(106, 11), false);
});

test('tab groups keep one tab stop, preserve disabled items and respect the plugin key handler', () => {
    const clicks = [];
    const action = label => ({tagName:'BUTTON', isConnected:true, childNodes:[],
        style:{height:'24px'},props:{'aria-label':label, onClick:()=>clicks.push(label)}});
    const tabs = (names, vertical) => {
        const bar = { tagName:'DIV', childNodes:names.map(action), isConnected:true,
            props:{role:'tablist', 'aria-orientation':vertical?'vertical':'horizontal'} };
        bar.childNodes.forEach((item,i)=>{
            item.parentNode=bar;
            Object.assign(item.props, {role:'tab', tabIndex:i===0?0:-1, 'aria-selected':i===0, disabled:i===1});
        });
        return bar;
    };
    const top=tabs(['First','Disabled','Last'],false), side=tabs(['One','Off','Three'],true);
    const scene=create('',{},[top, side, action('Done')],()=>0);
    const key=name=>scene.key(name);
    const label=()=>scene.document.activeElement.props['aria-label'];
    const hits=scene.paint(0)[2];
    assert.deepEqual(Array.from(hits.filter(h=>h[7]==='tab'),h=>[h[6],h[8]]),
        [['First','true'],['Last','false'],['One','true'],['Three','false']]);
    key('Tab');
    assert.equal(label(),'First');
    top.childNodes[0].props.onKeyDown=e=>e.preventDefault();
    key('ArrowRight');
    assert.equal(label(),'First');
    delete top.childNodes[0].props.onKeyDown;
    key('ArrowRight');
    assert.equal(label(),'Last');
    key('Home');
    assert.equal(label(),'First');
    key('ArrowLeft');
    assert.equal(label(),'Last');
    key('Tab');
    key('ArrowRight');
    assert.equal(label(),'One');
    key('ArrowDown');
    assert.equal(label(),'Three');
    key('Tab');
    assert.equal(label(),'Done');
    key('BackTab');
    assert.equal(label(),'One');
    key('End');
    assert.equal(label(),'Three');
    assert.deepEqual(clicks,['Last','Last','Three','Three']);
});

test('color filter transitions pad matching lists with identity values and retire when reduced', () => {
    const parsed=[];
    const convert=s=>{
        parsed.push(s);
        if (s==='invert(1) saturate(2)') return [5,1,0,7,2,1];
        if (s==='invert(1)') return [5,1,0];
    };
    const ui=create('img{width:40px;height:40px;transition:filter 100ms linear}'+
        'img:hover{filter:invert(1) saturate(2)}',{tagName:'IMG',props:{src:'blob:null/test'}},[],
        ()=>0,undefined,()=>[32,32],convert);
    const paint=(t,reduced=false)=>ui.paint(t,reduced)[1].find(op=>op[0]===8)[7];
    assert.equal(paint(0),1);
    ui.hover(true);
    paint(10);
    assert.deepEqual(Array.from(paint(60)),[5,.5,0,7,1.5,1]);
    assert.deepEqual(Array.from(paint(110)),[5,1,0,7,2,1]);
    assert.deepEqual(parsed,['invert(1) saturate(2)']);
    ui.document.body.childNodes[0].style={filter:'invert(1)'};
    paint(120);
    assert.deepEqual(Array.from(paint(170)),[5,1,0,7,1.5,1]);
    assert.deepEqual(Array.from(paint(180,true)),[5,1,0]);
});

test('a local CSS background uses one tile, stays out of layout and preserves the button hit area', () => {
    const requests=[];
    const box=(rules,src='blob:null/local')=>{
        const scene=create('.card{width:80px;height:50px;background-image:url('+src+');'+rules+'}',
            {className:'card',props:{className:'card',onClick(){},'aria-label':'Card'}},[],()=>0,undefined,raw=>{
                requests.push(raw);
                return [40,10];
            });
        const [,ops,hits]=scene.paint(0);
        const pictures=ops.filter(op=>op[0]===8);
        assert.deepEqual(Array.from(hits[0]).slice(0,4),[0,0,80,50]);
        assert.ok(pictures.length<=1);
        return pictures.length ? Array.from(pictures[0][11]) : undefined;
    };
    assert.deepEqual(box(''),[0,0,40,10,3]);
    assert.deepEqual(box('background-position:center;background-size:contain;background-repeat:no-repeat'),[0,15,80,20,0]);
    assert.deepEqual(box('background-size:cover;background-position:center;background-repeat:no-repeat'),[-60,0,200,50,0]);
    assert.deepEqual(box('background-size:25% auto;background-repeat:repeat-y;background-position:right top'),[60,0,20,5,2]);
    assert.deepEqual(box('background-size:2px 1px;background-repeat:repeat no-repeat'),[0,0,2,1,1]);
    assert.deepEqual(box('background-size:1px 1px','data:image/png;base64,AA=='),[0,0,1,1,3]);
    assert.equal(box('background-size:0 50%'),undefined);
    assert.deepEqual(box('background:#f00 url(blob:null/a) center/cover no-repeat'),[-60,0,200,50,0]);
    assert.deepEqual(box('background:url(blob:null/a) right 3px bottom / 10px auto no-repeat'),[67,47.5,10,2.5,0]);
    assert.deepEqual(box('background-position:center bottom 10%;background-repeat:no-repeat'),[20,36,40,10,0]);
    assert.deepEqual(box('background-position:bottom 5px left;background-repeat:no-repeat'),[0,35,40,10,0]);
    assert.deepEqual(box('background:top right 10%/25% auto no-repeat url(blob:null/a)'),[54,0,20,5,0]);
    assert.deepEqual(box('background:var(--cover) center / contain no-repeat;--cover:url("blob:null/a")'),
        [0,15,80,20,0]);
    assert.deepEqual(box('background:var(--layer);--layer:url(blob:null/b) center/contain repeat-x;'+
        'background-repeat:no-repeat!important;background-position:left bottom'),[0,30,80,20,0]);
    assert.deepEqual(box('background-position:left top!important;background:var(--fallback, url(blob:null/c)) center/contain no-repeat'),
        [0,0,80,20,0]);
    assert.equal(box('background:var(--dead) center/cover'),undefined);
    for (const malformed of ['center/', '/contain','left top/20px cover','right 2px right',
        'left 10px right 40%','top bottom','repeat-x repeat','no-repeat repeat-y','cover center','50%/100%/0'])
        assert.deepEqual(box('background:#123 '+malformed),[0,0,40,10,3]);
    requests.length=0;
    for (const url of ['file:///x.png','https://example.org/a.png','../relative.png','"javascript:void(0)"']) {
        assert.equal(box('',url),undefined);
    }
    assert.equal(requests.length,0);
});

test('background clips keep the original gradient origin, rounded edges and button hit area', () => {
  const draw = clip => create('.tile{width:100px;height:60px;box-sizing:border-box;padding:4px;' +
    'border:2px solid transparent;border-radius:9px;background-color:#abcdef;' +
    'background-image:linear-gradient(#fff,#000);background-repeat:no-repeat;' +
    'background-clip:' + clip + '}', { className: 'tile', onclick() {} }, [], () => 0).paint(0);
  const full = draw('border-box'), inset = draw('padding-box'), content = draw('content-box');
  const fill = f => f[1].find(op => op[0] === 0 && op[5] === 0xffabcdef);
  const gradient = f => f[1].find(op => op[0] === 6);
  const [x, y] = fill(full).slice(1, 3);
  assert.deepEqual(Array.from(fill(inset).slice(1, 5)), [x+2, y+2, 96, 56]);
  assert.equal(fill(inset)[6], 7);
  assert.deepEqual(Array.from(fill(content).slice(1, 5)), [x+6, y+6, 88, 48]);
  assert.equal(fill(content)[6], 3);
  assert.equal(gradient(inset)[8], undefined);
  assert.deepEqual(Array.from(gradient(content)[8]), [-4, -4, 96, 56, 0]);
  assert.deepEqual(Array.from(content[2][0].slice(0, 4)), Array.from(full[2][0].slice(0, 4)));
});

test('sized gradient tiles share the raster budget and shorthand clears previous dimensions', () => {
    const paint=more=>create('.tile{width:100px;height:60px;background-size:20px 30px;background-position:bottom right;'+
        'background-repeat:no-repeat;background-image:linear-gradient(#fff,#000);'+more+'}',
        {className:'tile'},[],()=>0).paint(0);
    const first=paint('');
    assert.deepEqual(Array.from(first[1].find(op=>op[0]===6)[8]),[80,30,20,30,0]);
    assert.equal(first[9],1);
    const after=paint('background:linear-gradient(#f00,#00f)');
    assert.equal(after[1].find(op=>op[0]===6)[8],undefined);
    assert.equal(after[9]??0,0);
    const layer=paint('background:no-repeat #def linear-gradient(to right, #fff, #000) left bottom 5px / 50% 20px');
    assert.deepEqual(Array.from(layer[1].find(op=>op[0]===6)[8]),[0,35,50,20,0]);
    assert.ok(layer[1].some(op=>op[0]===0 && op[5]===0xffddeeff));
});

test('image positioning preserves percentages and edge offsets until object-fit is resolved', () => {
    const image={tagName:'IMG',isConnected:true,childNodes:[],props:{src:'blob:null/pos'}};
    const position=value=>{
        const scene=create('img{width:100px;height:50px;object-fit:cover;object-position:'+value+'}',{},[image],()=>0,undefined,()=>[240,80]);
        return scene.paint(0)[1].find(op=>op[0]===8)[10];
    };
    for (const [v,expected] of [
        ['top',[.5,0,0,0]], ['30%',[.3,0,.5,0]], ['right center',[1,0,.5,0]],
        ['bottom left',[0,0,1,0]], ['12px 30%',[0,12,.3,0]], ['-8px bottom',[0,-8,1,0]],
        ['bottom 2px right 20%',[.8,0,1,-2]],['left 1rem top 15%',[0,16,.15,0]]
    ]) assert.deepEqual(Array.from(position(v)),expected,v);
    for (const v of ['top 4px','1px left','right left','left 5px top','center 30% center 0','1e10px'])
        assert.equal(position(v),undefined,v);
});

test('only local image sources resolve, maintain aspect ratio and update on the next paint', () => {
    const calls = [];
    const image = {tagName:'IMG',isConnected:true,childNodes:[],props:{src:'blob:null/one'}};
    const scene = create('img{width:120px;object-fit:contain}',{},[image],()=>0,undefined, (src,frame)=>{
        calls.push([src,frame]);
        return src==='blob:null/one' ? [240,80] : undefined;
    });
    const picture=()=>scene.paint(0)[1].find(op=>op[0]===8);
    const first=picture();
    assert.deepEqual([first[3],first[4],first[8]],[120,40,1]);
    image.props.src = 'https://invalid.example/private.png';
    assert.equal(picture(),undefined);
    image.props.src = 'file:///private.png';
    assert.equal(picture(),undefined);
    image.props.src = 'data:image/png;base64,invalid';
    assert.equal(picture(),undefined);
    assert.deepEqual(calls.map(c=>c[0]),['blob:null/one','data:image/png;base64,invalid']);
    assert.notEqual(calls[0][1],calls[1][1]);
});

test('sheet media rules follow the same mounted viewport without reparsing on every paint', () => {
  let light = false;
  const window = {innerWidth:960, innerHeight:650};
  const target = {tagName:'DIV', className:'tile', childNodes:[]};
  const body = {tagName:'BODY',childNodes:[target],classList:{contains:name=>name==='theme-light' && light}};
  target.parentNode=body;
  const style = {tagName:'STYLE', textContent:[
    '.tile{height:12px}',
    '@media print{.tile{height:700px}}',
    '@media only screen and (min-width:60em){.tile{height:21px;',
    '  @media (orientation:landscape){height:24px}',
    '  @media (prefers-color-scheme:light){height:28px}}}',
    '@media (height < 500px), (width:601px){.tile{height:35px}}',
    '@media screen and (prefers-reduced-motion: reduce){.tile{height:40px}}',
    '@supports(unknown){@media screen{.tile{height:888px}}}',
    '@media not (unknown:bad){.tile{height:999px}}'
  ].join('')};
  const document={body,documentElement:body,head:{childNodes:[style]}};
  const ui=runInNewContext(source(layout),{document,window},{timeout:1000})(()=>0);
  const css='@media (max-width: 37.5rem){.tile{height:47px}}.other{height:3px}';
  const paint=reduced=>ui.paint(320,false,css,0,!!reduced)[0];
  const counts=()=>Array.from(new Uint16Array(ui.inspect(css)));
  assert.equal(paint(),24);
  assert.deepEqual(counts(),[0,0]);
  light=true;
  assert.equal(paint(),28);
  light=false;
  window.innerHeight=960;
  assert.equal(paint(),21);
  window.innerWidth=920;
  assert.equal(paint(),12);
  window.innerHeight=499;
  assert.equal(paint(),35);
  window.innerWidth=601;
  window.innerHeight=900;
  assert.equal(paint(),35);
  assert.equal(paint(true),40);
  window.innerWidth=600;
  assert.equal(paint(true),47);
  assert.deepEqual(counts(),[1,0]);
  window.innerWidth=650;
  assert.equal(paint(),12);
  assert.deepEqual(counts(),[0,0]);
  style.textContent='.tile{height:10px; @media screen{height:20px} height:30px}';
  assert.equal(paint(),30);
});

test('unknown media conditions never unhide children or leak the following rule', () => {
  const query=condition=>create('.card{height:10px}@media '+condition+'{.card{height:70px}}',
    {className:'card'}).paint(0)[0];
  for (const input of ['print','unknown','not (unsupported: 1)','screen and','screen and (width >= 400)',
    '(min-width:10vw)','only (max-height: 400px)','(min-width: 0px) and (height: nope)','x'.repeat(513)])
    assert.equal(query(input),10,input);
  for (const input of ['screen','all','not print','unknown, (max-width: 1200px)',
    '(MIN-HEIGHT:50rem) and (width>800px)','(prefers-reduced-motion: no-preference)'])
    assert.equal(query(input),70,input);
});

test('individual conditional wrappers preserve the existing stylesheet selector budget', () => {
  const css='@media (min-width:720px){.tile{height:27px}}'.repeat(512);
  assert.equal(create(css, {className:'tile'}).paint(0)[0],27);
  assert.throws(()=>create(css+'.tile{height:25px}',{className:'tile'}).paint(0),/Too many/);
});

function flexFixture(parent,styles) {
  const pressed=[];
  const children=styles.map((style,i)=>({
    tagName:'BUTTON', isConnected:true, className:'c'+i,
    props:{'aria-label':'cell '+i,onClick:()=>pressed.push(i)},childNodes:[]
  }));
  const css='.row{display:flex;'+parent+'}button{height:20px}'+styles.map((s,i)=>'.c'+i+'{'+s+'}').join('');
  const scene=create(css,{className:'row'},children);
  const result=scene.paint(0);
  const bounds=Array.from(result[2].filter(h=>h[5]),h=>Array.from(h.slice(0,4)).map(n=>Math.round(n*100)/100));
  return {height:result[0],bounds,pressed,click:scene.click};
}

test('weighted flex lines grow, shrink and redistribute space at min and max constraints', () => {
  const row=flexFixture('width:320px;gap:10px',[
    'flex:0 0 60px','flex:1','flex:2 1 0'
  ]);
  assert.deepEqual(row.bounds,[[0,0,60,20],[70,0,150,20],[160,0,320,20]]);
  row.click(64,10);
  row.click(148,9);
  row.click(317,9);
  assert.deepEqual(row.pressed,[1,2]);
  const grow=flexFixture('width:160px',['flex:1;max-width:40px','flex:1']);
  assert.deepEqual(grow.bounds,[[0,0,40,20],[40,0,160,20]]);
  const shrink=flexFixture('width:185px;column-gap:5px',[
    'width:55px;flex-shrink:0','flex:1 1 100px;min-width:80px','width:100px'
  ]);
  assert.deepEqual(shrink.bounds,[[0,0,55,20],[60,0,140,20],[145,0,185,20]]);
  const mixed=flexFixture('width:210px;justify-content:center',[
    'flex:0 0 25%;margin-right:5px','flex:1 0 40px;flex-grow:0'
  ]);
  assert.deepEqual(mixed.bounds,[[56.25,0,108.75,20],[113.75,0,153.75,20]]);
});

test('wrapped flex rows keep row gaps, individual alignment and mouse targets together', () => {
  const row=flexFixture('width:130px;gap:6px 10px;flex-wrap:wrap;align-items:center;justify-content:space-between',
    ['width:60px','width:60px;height:32px','width:55px;align-self:flex-end','width:42px;height:30px']);
  assert.equal(row.height,68);
  assert.deepEqual(row.bounds,[[0,6,60,26],[70,0,130,32],[0,48,55,68],[88,38,130,68]]);
  row.click(2,40);
  row.click(55,36);
  row.click(64,12);
  assert.deepEqual(row.pressed,[]);
  row.click(2,60);
  row.click(92,42);
  assert.deepEqual(row.pressed,[2,3]);
  const column=flexFixture('width:100px;height:100px;flex-direction:column;justify-content:space-between;align-items:end',
    ['width:35px','width:20px;align-self:center']);
  assert.deepEqual(column.bounds,[[65,0,100,20],[40,80,60,100]]);
});

test('nested auto-sized actions keep their measured text, both borders and column gap', () => {
  const button=text=>({tagName:'BUTTON', isConnected:true, childNodes:[{nodeType:3,textContent:text,data:text}],
    props:{'aria-label':text,onClick(){}}});
  const group={tagName:'DIV',className:'actions',childNodes:[button('longer label'),button('OK')]};
  for (const child of group.childNodes) child.parentNode=group;
  const icon={tagName:'DIV',className:'icon',childNodes:[]};
  const css='.row,.actions{display:flex;gap:8px}.icon{width:36px;flex-shrink:0}'+
    'button{height:24px;padding:0 5px;border:1px solid #abc}';
  const ui=create(css,{className:'row'},[icon,group],()=>0,(text,w,fs,m,b,intrinsic)=>intrinsic?text.length*8:18);
  const boxes=Array.from(ui.paint(0)[2].filter(h=>h[5]),h=>[h[0],h[2]]);
  assert.deepEqual(boxes,[[44,152],[160,188]]);
});

test('inline flex fits keycaps, ignores whitespace gaps and leaves the next word on the line', () => {
  const text = textContent => ({nodeType:3, textContent, childNodes:[]});
  const key = (textContent, tagName='KBD') => ({tagName, className:'bp-keycap', textContent, childNodes:[]});
  const chord = {tagName:'DIV',className:'bp-key-combo',childNodes: [
    key('Ctrl'), text(' '), key('Shift','SPAN'), text('  '), key('R'), text(' ')
  ]};
  for (const child of chord.childNodes) child.parentNode = chord;
  const measure = (text, width, size, mono, bold, intrinsic) => intrinsic ? text.length * 8 : 16;
  const paint = css => create(css, {tagName:'P'}, [text('Run '),chord,text(' now')], undefined,measure).paint(0);
  const labels = css => Array.from(paint(css)[1]).filter(op=>op[0]===1).map(op=>[op[6],op[1],op[3]]);
  assert.deepEqual(labels(''), [['Run ',0,32],['Ctrl',37,32],['Shift',83,40],['R',137,8],[' now',150,32]]);
  assert.deepEqual(labels('.bp-key-combo{gap:0}.bp-keycap{padding:0}'),
    [['Run ',0,32],['Ctrl',32,32],['Shift',64,40],['R',104,8],[' now',112,32]]);
  const [,ops] = paint('p{width:144px}');
  const at = name => ops.find(op=>op[0]===1 && op[6]===name);
  assert.ok(at('Ctrl')[2] > at('Run ')[2]);
  assert.equal(at('Ctrl')[2], at('R')[2]);
  assert.ok(at(' now')[2] > at('Shift')[2]);
});

test('missing and blank title properties leave passive panels click-through', () => {
  const row = title => create('div{height:40px}', {title}).paint(0)[2];
  for (const label of [undefined,null,'','  ']) assert.equal(row(label).length,0);
  assert.equal(row('Details').length,1);
  assert.equal(create('div{height:40px}',{title:'',onMouseEnter(){}}).paint(0)[2].length,1);
});

test('individual corner cascade keeps CSS axes, variables, borders and shadows together', () => {
  const tile = {tagName:'BUTTON', className:'tile', childNodes:[], onclick() {}};
  const paint = css => {
    const [h,ops,areas] = create('.tile{width:80px;height:40px;background-color:#123456;' +
      'border:2px solid #fff;box-shadow:2px 2px #fff,inset 0 0 0 2px #000;' + css + '}',{},[tile]).paint(0);
    const draws = Array.from(ops);
    const fill = draws.find(op=>op[0]===0 && op[5]===0xff123456);
    const edge = draws.find(op=>op[0]===7);
    const shadows = draws.filter(op=>op[0]===11);
    return {h,areas:JSON.stringify(areas),corners:fill[6],w:fill[3],height:fill[4],edge:edge[5],
      outer:shadows[0][6],inner:shadows[1][6]};
  };
  const base=paint('border-radius:7px');
  assert.equal(base.corners,7);
  const mixed=paint('--shape:20px 4px 10px / calc(24px / 2) 8px 6px;' +
    'border-top-left-radius:5px 9px!important;border-radius:var(--shape);border-bottom-left-radius:0');
  assert.equal(mixed.h,base.h);
  assert.equal(mixed.areas,base.areas);
  for(const part of [mixed.corners,mixed.edge,mixed.outer])
    assert.deepEqual(Array.from(part),[5,9,4,8,10,6,0,0]);
  assert.deepEqual(Array.from(mixed.inner),[3,7,2,6,8,4,0,0]);
  const reset=paint('border-top-right-radius:8px;border-radius:3px 6px');
  assert.deepEqual(Array.from(reset.corners),[3,3,6,6,3,3,6,6]);
  const pct=paint('border-radius:50%;border-bottom-right-radius:0 0');
  assert.deepEqual(Array.from(pct.corners),[pct.w/2,pct.height/2,pct.w/2,pct.height/2,0,0,pct.w/2,pct.height/2]);
});

test('box shadows sit on the correct side of a fill and border without changing layout or input', () => {
  const base = '.holder{padding:20px}.tile{background:#345678;color:#ed7722;font-size:16px;' +
    'border:2px solid #101010;border-radius:7px;width:70px;height:28px;}';
  const css = base + ':root{--focus:0 0 0 .25em currentColor}' +
    '.tile{box-shadow:var(--focus),#654321 1px -2px 6px -1px,inset 0 -2px #798877}';
  const tile={ tagName:'BUTTON', className:'tile', childNodes:[], onclick() {} };
  const layout = create(css,{ className:'holder' },[tile]);
  const [h,ops,areas] = layout.paint(0);
  const [originalHeight,,originalAreas] = create(base,{ className:'holder' },[tile]).paint(0);
  assert.equal(h,originalHeight);
  assert.equal(JSON.stringify(areas),JSON.stringify(originalAreas));
  const relevant = Array.from(ops).filter(op=>op[0]===7||op[0]===11||op[5]===0xff345678);
  assert.deepEqual(relevant.map(op=>op[0]),[11,11,0,11,7]);
  const [blur, ring, fill, inset] = relevant;
  assert.deepEqual(Array.from(blur.slice(5)),[0xff654321,7,1,-2,6,-1,0]);
  assert.deepEqual(Array.from(ring.slice(5)),[0xffed7722,7,0,0,0,4,0]);
  assert.deepEqual(Array.from(inset.slice(5)),[0xff798877,5,0,-2,0,0,1]);
  assert.equal(inset[1],fill[1]+2);
  assert.equal(inset[3],fill[3]-4);
});

test('nested color functions, viewport spread, hover removal, opacity bounds and invalid shadows', () => {
  const root = {className:'tile'};
  const base = '.tile{height:50px;background:#342012;box-shadow:0 0 0 3px #112233}';
  const shadows = frame => Array.from(frame[1]).filter(op=>op[0]===11);
  const ui = create(base+'.tile{box-shadow:inset 0 0 0 100vmax rgb(3, 4, 5),-7px 1px 4px #332211;opacity:.5}'+
    '.tile:hover{box-shadow:none}', root, [], v=>v==='rgb(3, 4, 5)'?0xff030405:undefined);
  const frame = ui.paint(0);
  const [outer,inner] = shadows(frame);
  assert.equal(inner[10],1200);
  assert.equal(inner[5],0xff030405);
  const group = frame[1].find(op=>op[0]===4);
  assert.ok(group[2]<=outer[1]-13 && group[3]<=outer[2]-5 && group[4]>=320 && group[5]>=outer[2]+outer[4]+7);
  ui.hover(true);
  assert.equal(shadows(ui.paint(50)).length,0);
  for (const bad of ['0 1px -1px #fff','inset inset 1px 1px','1px','0 0,','none,0 1px',
    '0 1px url(bad)','5% 0','0 0 0 0 0','0 #fff 1px','0 1px #fff #000','0 1px,0 1px,0 1px,0 1px,0 1px']) {
    const first = shadows(create(base+'.tile{box-shadow:'+bad+'}',root,[],()=>undefined).paint(0));
    assert.equal(first.length,1,bad);
    assert.equal(first[0][5],0xff112233,bad);
  }
});

test('pressed styling follows a stable node, independently of hover, with no synthetic click', () => {
  const ui=create('.wrap{height:50px;background:#100010}.wrap:active{background:#00dd00}'+
    '.child{height:20px;width:30px;background:#012345}'+
    '.child:hover:not(:active){background:#234567}'+
    '.child:hover:active{background:#abcdef}.child:active:not(:hover){background:#ffeedd}',
    { className:'wrap' },[{ tagName:'DIV', className:'child', childNodes:[] }]);
  const [,,areas]=ui.paint(0);
  const id=areas.find(row=>row[2]-row[0]===30)[13];
  assert.ok(id>0);
  const fills=time=>Array.from(ui.paint(time)[1]).filter(op=>op[0]===0).map(op=>op[5]&0xffffff);
  ui.move(10,5);
  assert.deepEqual(fills(1),[0x100010,0x234567]);
  assert.equal(ui.press(id),true);
  assert.deepEqual(fills(2),[0x00dd00,0xabcdef]);
  const target=ui.document.body.childNodes[0].childNodes[0];
  assert.equal(ui.document[Symbol.for('betterphoenix.active')].has(target),true);
  ui.move(-1,-1);
  assert.deepEqual(fills(3),[0x00dd00,0xffeedd]);
  assert.equal(ui.press(0),true);
  assert.deepEqual(fills(4),[0x100010,0x012345]);
  assert.equal(ui.document[Symbol.for('betterphoenix.active')],undefined);
  assert.equal(ui.press(99999),false);
});

test('a relative active selector creates a hit only for its matching child and follows replacement', () => {
  const child=() => ({ tagName:'DIV', className:'handle', childNodes:[] });
  const root={className:'strip'};
  const ui=create('.strip{height:30px}.handle{width:24px;height:12px}'+
    '.strip:has(> .handle:active){background:#123456}',root,[child()]);
  const [,,areas]=ui.paint(0);
  assert.equal(areas.length,1);
  assert.deepEqual(Array.from(areas[0].slice(0,4)),[0,0,24,12]);
  const first=areas[0][13];
  assert.equal(ui.press(first),true);
  assert.equal(ui.paint(1)[1].some(op=>op[5]===0xff123456),true);
  const parent=ui.document.body.childNodes[0];
  const other=child();
  other.parentNode=parent;
  parent.childNodes=[other];
  const [,ops,after]=ui.paint(2);
  assert.equal(ops.some(op=>op[5]===0xff123456),false);
  assert.notEqual(after[0][13],first);
  assert.equal(ui.press(0),true);
  assert.equal(ui.press(first),false);
  assert.equal(ui.press(after[0][13]),true);
  assert.equal(ui.paint(3)[1].some(op=>op[5]===0xff123456),true);
});

test('a checkbox and its label share one pointer target and one tab stop', () => {
  const box={tagName:'INPUT',props:{type:'checkbox'},childNodes:[]};
  const ui=create('label{display:flex;height:40px}input{width:18px;height:18px}'+
    'input:active{background:#f04177}',{tagName:'LABEL'},[box]);
  const [,,areas]=ui.paint(0);
  assert.equal(areas.length,2);
  const [label,field]=areas;
  assert.equal(label[5],0);
  assert.ok(field[5]>0);
  assert.equal(label[13],field[13]);
  assert.ok(label[13]>0);
  assert.equal(ui.press(label[13]),true);
  const active=ui.document[Symbol.for('betterphoenix.active')];
  assert.ok(active.has(box) && active.has(box.parentNode));
  assert.equal(ui.paint(1)[2][0][13],field[13]);
  assert.equal(ui.press(0),true);
  box.props.disabled=true;
  assert.equal(ui.paint(2)[2].length,0);
});

test('a selected popup range retains keyboard input after pointer leave and drops it on replacement', () => {
  const changes=[];
  const props={type:'range',min:0,max:100,value:10,
    onChange(event) {
      if (event.type==='change') changes.push(props.value=event.currentTarget.valueAsNumber);
    },
    onPointerCancel() { changes.push('cancel'); }};
  const slider={nodeType:1,tagName:'INPUT',props,style:{width:'200px',height:'24px'},childNodes:[]};
  const popup={nodeType:1,tagName:'DIV',className:'bp-menu',role:'menu',childNodes:[slider],
    contains:node=>popup.childNodes.includes(node)};
  slider.parentNode=popup;
  const document={popup,head:{childNodes:[]}};
  const ui=runInNewContext(source(layout),{document,window:{innerWidth:1280,innerHeight:720}})();
  const paint=()=>ui.paint(240,true);
  const [x,y,right,bottom,range]=paint()[2][0];
  const w=right-x,h=bottom-y;
  assert.ok(range>0);
  ui.event(x+w/2,y+h/2,'drag',range);
  ui.event(0,0,'cancelRange',range);
  assert.deepEqual(changes,['cancel']);
  ui.event(x+w/2,y+h/2,'click',range);
  ui.event(-1,-1,'hover');
  paint();
  ui.event(0,0,'right');
  assert.deepEqual(changes,['cancel',50,51]);
  const replacement={...slider,props:{...props,value:18}};
  popup.childNodes=[replacement];
  paint();
  ui.event(0,0,'right');
  assert.deepEqual(changes,['cancel',50,51]);
});

function scrollFixture(style = {}) {
  const clicked = [], changed = [];
  function node(tagName, style, children = [], props = {}) {
    const item = { tagName, style, nodeType: 1, isConnected: true, childNodes: children, props,
      contains(other) {
        for (; other; other = other.parentNode) if (other === this) return true;
        return false;
      } };
    for (const child of children) child.parentNode = item;
    return item;
  }
  const rows = Array.from({ length: 6 }, (_, index) =>
    node('BUTTON', { height: '30px', width: '140px' }, [], {
      'aria-label': 'Row ' + index, onClick: () => clicked.push(index)
    }));
  const list = node('DIV', { width: '150px', height: '60px', overflowY: 'auto', ...style }, rows);
  const footer = node('BUTTON', { height: '30px' }, [], { 'aria-label': 'Done', onClick: () => clicked.push(6) });
  const root = node('DIV', {}, [list, footer, node('DIV', { height: '210px' })]);
  const document = {
    bpDialog: root, body: node('BODY', {}), head: { childNodes: [] },
    [Symbol.for('betterphoenix.scroll')]: target => changed.push(target)
  };
  const panel = runInNewContext(source(layout), { document, window: { innerWidth: 800, innerHeight: 600 } },
    { timeout: 1000 })(() => null);
  const paint = () => panel.paint(320, false, '', 0, false, undefined, 180);
  const names = () => Array.from(paint()[2], r => r[6]);
  const key = (key, x = 10, y = 10) => panel.event(x, y, 'key:' + key);
  return { rows, root, list, document, panel, paint, names, key, clicked, changed };
}

test('wheel scrolls only the pointed list, clips rows and chains at the boundary', () => {
  const { list, names, panel, key, clicked, changed, paint } = scrollFixture();
  assert.deepEqual(names(), ['Row 0', 'Row 1', 'Done']);
  key('WheelDown');
  const frame = paint();
  assert.deepEqual(changed, [list]);
  assert.deepEqual(Array.from(frame[2], h => [h[6], h[1], h[3]]),
    [['Row 1', 0, 6], ['Row 2', 6, 36], ['Row 3', 36, 60], ['Done', 60, 90]]);
  panel.event(15, 10, 'click');
  panel.event(15, 64, 'click');
  assert.deepEqual(clicked, [2, 6]);
  key('WheelDown');
  key('WheelDown');
  assert.deepEqual(names(), ['Row 4', 'Row 5', 'Done']);
  key('WheelDown');
  assert.equal(paint()[2].at(-1)[1], 6);
  key('WheelUp', 250, 12);
  assert.equal(paint()[2].at(-1)[1], 60);
  assert.equal(changed.length, 3);
});

test('keyboard reveals clipped rows before activation and respects contained scroll boundaries', () => {
  const { rows, document, names, key, clicked, paint } = scrollFixture({ overscrollBehavior: 'contain' });
  paint();
  key('focus');
  key('Tab');
  key('Tab');
  assert.equal(document.activeElement, rows[2]);
  assert.deepEqual(names(), ['Row 1', 'Row 2', 'Done']);
  key('Enter');
  assert.deepEqual(clicked, [2]);
  key('PageDown');
  key('PageDown');
  key('PageDown');
  assert.deepEqual(names(), ['Row 4', 'Row 5', 'Done']);
  key('PageDown');
  assert.equal(paint()[2].at(-1)[1], 60);
  key('Enter');
  assert.deepEqual(clicked, [2]);
  assert.deepEqual(names(), ['Row 2', 'Row 3', 'Done']);
});

test('scrollbar parts resolve the scrolling element’s variables, specificity and clipped thumb', () => {
  const { panel, root, list, key, changed } = scrollFixture();
  root.className = 'dialog';
  list.className = 'list';
  const css = `
    .dialog { --track: #012345; --ink: #ef4567 }
    .list { --ink: #234567; --size: 10px }
    .dialog::-webkit-scrollbar { width: 6px }
    .dialog::-webkit-scrollbar-thumb { background-color: var(--ink) }
    .list::-webkit-scrollbar { width: var(--size) }
    .list::-webkit-scrollbar-track { background: var(--track) }
    .list::-webkit-scrollbar-thumb:vertical {
      background-color: var(--ink) !important; border: 2px solid transparent;
      border-radius: 5px; background-clip: padding-box;
    }
    .dialog .list::-webkit-scrollbar-thumb { background: #ff0000; background-clip: padding-box }
    .list::-webkit-scrollbar-thumb:horizontal { background: #0000ff !important }
  `;
  const draw = () => panel.paint(320, false, css, 0, false, undefined, 180);
  const parts = frame => Array.from(frame[1]).filter(op => op[0] === 0 &&
    [0xff012345, 0xff234567, 0xffef4567, 0xffff0000, 0xff0000ff].includes(op[5]));
  const before = draw(), first = parts(before);
  assert.deepEqual(first.map(op => [op[3], op[4], op[5]]).slice(0, 2),
    [[10, 60, 0xff012345], [6, 16, 0xff234567]]);
  assert.equal(first[1][6], 3);
  assert.equal(first.length, 3);
  assert.equal(first[2][3], 6);
  assert.equal(first[2][5], 0xffef4567);
  assert.deepEqual(Array.from(before[2], h => h[6]), ['Row 0', 'Row 1', 'Done']);
  key('WheelDown');
  assert.deepEqual(changed, [list]);
  const moved = parts(draw());
  assert.ok(moved[1][2] > first[1][2]);
  assert.equal(moved[2][2], first[2][2]);
});

test('hiding scrollbar parts preserves the host, keyboard access and scroll range', () => {
  const { panel, key, changed, list } = scrollFixture();
  const draw = css => panel.paint(320, false, css, 0, false, undefined, 180);
  const names = frame => Array.from(frame[2], h => h[6]);
  const bars = frame => Array.from(frame[1]).filter(op => op[0] === 0 &&
    (op[5] === 0x57ffffff || op[5] === 0x52ffffff));
  const original = draw('');
  assert.equal(bars(original).length, 2);
  for (const rule of ['::-webkit-scrollbar{display:none}', '::-webkit-scrollbar{width:0}',
    '*::-webkit-scrollbar-thumb{visibility:hidden}', '::-webkit-scrollbar-thumb{background:transparent}']) {
    const frame = draw(rule);
    assert.deepEqual(names(frame), names(original));
    assert.equal(bars(frame).length, 0);
  }
  key('Tab');
  draw('::-webkit-scrollbar{display:none}');
  key('PageDown');
  assert.deepEqual(changed, [list]);
  assert.notDeepEqual(names(draw('::-webkit-scrollbar{display:none}')), names(original));
  assert.equal(bars(draw('')).length, 2);
});

test('horizontal and vertical scrollbars meet at one themed corner inside the viewport', () => {
  const { panel, list, rows } = scrollFixture({ overflowX: 'auto' });
  list.className = 'list';
  for (const row of rows) row.style.width = '300px';
  const frame = panel.paint(320, false, `
    .list::-webkit-scrollbar { width: 9px; height: 5px }
    .list::-webkit-scrollbar-thumb:horizontal { background: #123456 }
    .list::-webkit-scrollbar-thumb:vertical { background: #456789 }
    .list::-webkit-scrollbar-track-piece { background: #789abc }
    .list::-webkit-scrollbar-corner { background: #abcdef }
  `, 0, false, undefined, 180);
  const part = ink => Array.from(frame[1]).filter(op => op[0] === 0 && op[5] === ink);
  const [vertical, horizontal] = part(0xff789abc);
  const [corner] = part(0xffabcdef);
  assert.equal(part(0xff123456)[0][4], 5);
  assert.equal(part(0xff456789)[0][3], 9);
  assert.deepEqual(Array.from(corner.slice(1, 5)), [vertical[1], horizontal[2], 9, 5]);
  assert.equal(vertical[2] + vertical[4], corner[2]);
  assert.equal(horizontal[1] + horizontal[3], corner[1]);
});

test('long menus share theme colors and keep wheel input after hiding the scrollbar', () => {
  const popup = { tagName: 'DIV', nodeType: 1, role: 'menu', className: 'bp-menu', childNodes: [] };
  popup.childNodes = Array.from({ length: 20 }, (_, i) => ({
    tagName: 'DIV', nodeType: 1, role: 'menuitem', className: 'bp-menu-item', parentNode: popup,
    style: { height: '36px' }, childNodes: [], 'aria-label': 'Row ' + i, onclick() {}
  }));
  const document = { popup, head: { childNodes: [] } };
  const ui = runInNewContext(source(layout), { document, window: { innerWidth: 800, innerHeight: 600 } })();
  ui.menuViewport.height = 200;
  const draw = css => ui.paint(240, true, '.bp-menu::-webkit-scrollbar-thumb{background:#4422aa}' + css);
  const thumb = frame => Array.from(frame[1]).find(op => op[0] === 0 && op[5] === 0xff4422aa);
  const initial = thumb(draw(''));
  assert.equal(initial[3], 3);
  assert.equal(thumb(draw('.bp-menu::-webkit-scrollbar{display:none}')), undefined);
  ui.event(30, 35, 'wheelDown');
  assert.ok(thumb(draw(''))[2] > initial[2]);
});

test('standard scrollbar colors inherit and supersede vendor rules until reset', () => {
  const { panel, root, list } = scrollFixture();
  root.className = 'dialog';
  list.className = 'list';
  const draw = css => Array.from(panel.paint(320, false,
    '.dialog{scrollbar-color:#123456 #789abc}::-webkit-scrollbar-thumb{background:#654321}' + css,
    0, false, undefined, 180)[1]).filter(op => op[0] === 0 &&
      [0xff123456, 0xff789abc, 0xff654321].includes(op[5])).map(op => op[5]);
  assert.deepEqual(draw(''), [0xff789abc, 0xff123456, 0xff789abc, 0xff123456]);
  assert.deepEqual(draw('.list{scrollbar-color:auto}'), [0xff654321, 0xff789abc, 0xff123456]);
});

test('theme scrollbars paint both colors, honor width and keep list input available when hidden', () => {
  const { list, panel, key, changed } = scrollFixture();
  list.className = 'fixture-list';
  const draw = style => panel.paint(320, false, '.fixture-list{' + style + '}', 0, false, undefined, 180);
  const bars = frame => Array.from(frame[1]).filter(op => op[0] === 0 &&
    (op[5] === 0xff123456 || op[5] === 0xff789abc));
  const rule = 'overflow: hidden auto; scrollbar-color: #123456 #789abc; overscroll-behavior: auto contain;';
  const colored = bars(draw(rule + 'scrollbar-width: thin;'));
  assert.deepEqual(colored.map(op => [op[3], op[4], op[5]]), [[3, 60, 0xff789abc], [3, 20, 0xff123456]]);
  assert.equal(bars(draw(rule + 'scrollbar-width: none;')).length, 0);
  key('WheelDown');
  assert.deepEqual(changed, [list]);
  const scrolled = bars(draw(rule));
  assert.equal(scrolled[1][3], 4);
  assert.ok(scrolled[1][2] > colored[1][2]);
  assert.equal(bars(draw('scrollbar-color: #123456 invalid;')).length, 0);
  assert.equal(bars(draw('')).length, 0);
});
