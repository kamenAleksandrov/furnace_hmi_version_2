const assert = require('assert');
const {withDemoPage, sleep} = require('./hmi_web_demo_browser.cjs');

// Theme switch check: a probe theme whose every token differs from every colour
// of the generated themes. On every listed screen, no rendered colour (text,
// background, border, outline, shadow, gradient, SVG fill/stroke, ::before and
// ::after) may still be a theme colour; one that is was written as a literal.
// Not HMI: the demo page's frame shadow around the screen.
const THEME_PROBE = `(()=>{
 const themeRgb=new Set(),probe={},rgbOf=v=>{const m=v.match(/^#([0-9a-f]{6})/i);return m?parseInt(m[1],16):null;};
 const declared=[...document.querySelectorAll('#hmi-theme-tokens')].map(s=>s.textContent).join('');
 for(const m of declared.matchAll(/--[a-z0-9-]+:(#[0-9a-f]{6}|rgba\\((\\d+),(\\d+),(\\d+),[^)]*\\))/gi)){
  themeRgb.add(m[2]!==undefined?(+m[2]<<16)|(+m[3]<<8)|+m[4]:rgbOf(m[1]));
 }
 let seed=0x2468ac;const used=new Set();
 for(const token of HMI_THEME_TOKENS){let rgb;do{seed=(Math.imul(seed,1103515245)+12345)>>>0;rgb=(seed>>>8)&0xffffff;}while(themeRgb.has(rgb)||used.has(rgb));used.add(rgb);
  const current=getComputedStyle(document.documentElement).getPropertyValue('--'+token).trim(),alpha=(current.match(/rgba\\([^,]+,[^,]+,[^,]+,([^)]+)\\)/)||[])[1];
  const r=rgb>>16,g=(rgb>>8)&255,b=rgb&255;probe[token]=alpha!==undefined?'rgba('+r+','+g+','+b+','+alpha+')':'#'+rgb.toString(16).padStart(6,'0');}
 const apply=on=>{for(const token of HMI_THEME_TOKENS){if(on)document.documentElement.style.setProperty('--'+token,probe[token]);else document.documentElement.style.removeProperty('--'+token);}themeColors=null;};
 const parse=value=>{const out=[];for(const m of value.matchAll(/rgba?\\(([\\d.]+),?\\s*([\\d.]+),?\\s*([\\d.]+)(?:,?\\s*\\/?\\s*([\\d.]+))?\\)/g)){if(m[4]!==undefined&&+m[4]===0)continue;out.push((Math.round(+m[1])<<16)|(Math.round(+m[2])<<8)|Math.round(+m[3]));}
  for(const m of value.matchAll(/color\\(srgb ([\\d.]+) ([\\d.]+) ([\\d.]+)(?: \\/ ([\\d.]+))?\\)/g)){if(m[4]!==undefined&&+m[4]===0)continue;out.push((Math.round(m[1]*255)<<16)|(Math.round(m[2]*255)<<8)|Math.round(m[3]*255));}return out;};
 const problems=[];let checked=0;
 const inspect=(el,where)=>{for(const pseudo of [null,'::before','::after']){const cs=getComputedStyle(el,pseudo);if(pseudo&&(cs.content==='none'||cs.content===''))continue;if(!pseudo&&(cs.display==='none'||cs.visibility==='hidden'))return;
   const props=['color','background-color','background-image','box-shadow','fill','stroke'];
   for(const side of ['top','right','bottom','left'])if(parseFloat(cs['border-'+side+'-width'])>0)props.push('border-'+side+'-color');
   if(cs.outlineStyle!=='none'&&parseFloat(cs.outlineWidth)>0)props.push('outline-color');
   // SVG elements that paint no fill report the default black; the demo frame shadows the screen root.
   if(el instanceof SVGElement&&(cs.fill==='none'||!['rect','polygon','path','circle','ellipse','text'].includes(el.tagName)))props.splice(props.indexOf('fill'),1);
   if(el.classList.contains('screen'))props.splice(props.indexOf('box-shadow'),1);
   if(el instanceof SVGElement&&cs.stroke==='none')props.splice(props.indexOf('stroke'),1);
   if(!(el instanceof SVGElement)){props.splice(props.indexOf('fill'),1);props.splice(props.indexOf('stroke'),1);}
   for(const prop of props)for(const rgb of parse(cs.getPropertyValue(prop))){checked++;if(themeRgb.has(rgb)&&problems.length<12)problems.push(where+' '+(el.id?'#'+el.id:el.tagName.toLowerCase()+'.'+[...el.classList].join('.'))+(pseudo||'')+' '+prop+' #'+rgb.toString(16).padStart(6,'0')+' "'+(el.textContent||'').trim().slice(0,24)+'"');}}};
 const walk=where=>{const roots=[document.querySelector('.screen')];if(document.getElementById('message').open)roots.push(document.getElementById('message'));for(const root of roots)for(const el of [root,...root.querySelectorAll('*')])inspect(el,where);};
 const states={home:'render()',notifications:"render();document.getElementById('open-notifications').click()",programs:"switchMain('programs')",detail:"switchMain('programs');openProgram(0)",
  editor:"switchMain('programs');openProgram(0);openProgramEditor(0)",stage:"switchMain('programs');openProgram(0);openProgramEditor(0);openStageEditor(1)",
  loading:'loadDemoProgram(0)',graph:"beginDemoRun(0,60);runView='graph';render()",split:"beginDemoRun(0,60);runView='split';render()",furnace:"beginDemoRun(0,60);runView='furnace';render()",
  fault:"playScenario('overtemperature');window.clearInterval(scenarioPlayer.timer);for(let i=0;i<70;i++)stepScenario();render()",
  manual:"mainPage='manual';render()",overview:"switchMain('device','overview')",log:"switchMain('device','log')",maintenance:"switchMain('device','maintenance')",history:"switchMain('device','history')",info:"switchMain('device','info')",health:"switchMain('device','health')",
  display:"switchMain('settings');tab='display';render()",settingsPrograms:"switchMain('settings');tab='programs';render()",time:"switchMain('settings');tab='time';render();openClockDialog()",system:"switchMain('settings');tab='system';render();resetScopes()",
  connections:"demoFixtures.connection='enabled';switchMain('settings');tab='connections';render()",text:'render();previewTextKeyboard()',numeric:'render();previewNumericKeyboard()'};
 apply(true);
 try{for(const [name,js] of Object.entries(states)){resetDemoState();demoFixtures.connection='disabled';new Function(js)();walk(name);}}
 finally{resetDemoState();demoFixtures.connection='disabled';apply(false);render();}
 return JSON.stringify({checked,problems});
})()`;

// Pseudo-language check: every catalogue text becomes "[text~~~]" (about 30 %
// longer; printf conversions and {fields} kept). On every listed screen, visible
// text, aria-label and title with letters but no "[" did not come from the
// catalogue, unless it is data (program and device catalogue entries) or a
// language name, which is always shown in its own language.
const PSEUDO_PROBE = `(()=>{
 const pseudo={};for(const [id,text] of Object.entries(HMI_STRINGS.en)){if(!/[A-Za-z]/.test(text)||id==='UI_LAB_DECIMAL_SEPARATOR')continue;pseudo[id]='['+text+'~'.repeat(Math.ceil(text.length*.3))+']';}
 const data=new Set(['DEMO-1',...HMI_LANGUAGES.map(language=>language.name)]);
 for(const program of programCatalogue){data.add(program.name);if(program.material)data.add(program.material);}
 for(const part of deviceCatalogue){for(const value of Object.values(part))if(typeof value==='string')data.add(value);for(const task of part.tasks)for(const value of Object.values(task))if(typeof value==='string')data.add(value);}
 const isData=text=>[...data].some(value=>value&&text.includes(value));
 const found=[];
 const check=(text,where,what)=>{const value=(text||'').trim();if(value.length>1&&/[A-Za-z]/.test(value)&&!value.includes('[')&&!isData(value)&&found.length<12)found.push(where+' '+what+' "'+value.slice(0,40)+'"');};
 const walk=where=>{const roots=[document.querySelector('.screen')];if(document.getElementById('message').open)roots.push(document.getElementById('message'));
  for(const root of roots){const walker=document.createTreeWalker(root,NodeFilter.SHOW_TEXT);for(let n=walker.nextNode();n;n=walker.nextNode()){const el=n.parentElement;if(el&&el.closest('[hidden]'))continue;if(el&&getComputedStyle(el).display==='none')continue;check(n.nodeValue,where,'text');}
   for(const el of [root,...root.querySelectorAll('[aria-label],[title]')]){if(el.hasAttribute('aria-label'))check(el.getAttribute('aria-label'),where,'aria-label');if(el.hasAttribute('title'))check(el.getAttribute('title'),where,'title');}}};
 const states={home:'render()',notifications:"render();document.getElementById('open-notifications').click()",programs:"switchMain('programs')",detail:"switchMain('programs');openProgram(0)",
  editor:"switchMain('programs');openProgram(0);openProgramEditor(0)",stage:"switchMain('programs');openProgram(0);openProgramEditor(0);openStageEditor(1)",start:"switchMain('programs');openProgram(0);confirmStart(0)",
  loading:'loadDemoProgram(0)',graph:"beginDemoRun(0,60);runView='graph';render()",split:"beginDemoRun(0,60);runView='split';render()",furnace:"beginDemoRun(0,60);runView='furnace';render()",
  fault:"playScenario('overtemperature');window.clearInterval(scenarioPlayer.timer);for(let i=0;i<70;i++)stepScenario();render()",
  link:"playScenario('link-lost');window.clearInterval(scenarioPlayer.timer);for(let i=0;i<60;i++)stepScenario();render()",
  manual:"mainPage='manual';render()",overview:"switchMain('device','overview')",log:"switchMain('device','log')",maintenance:"switchMain('device','maintenance')",history:"switchMain('device','history')",info:"switchMain('device','info')",health:"switchMain('device','health')",
  display:"switchMain('settings');tab='display';render()",dim:"switchMain('settings');tab='display';render();[...document.querySelectorAll('#content button.card')][0].click()",settingsPrograms:"switchMain('settings');tab='programs';render()",time:"switchMain('settings');tab='time';render();openClockDialog()",
  system:"switchMain('settings');tab='system';render();resetScopes()",connections:"demoFixtures.connection='enabled';switchMain('settings');tab='connections';render()",
  text:'render();previewTextKeyboard()',numeric:'render();previewNumericKeyboard()'};
 hmiStringOverride=pseudo;
 try{for(const [name,js] of Object.entries(states)){resetDemoState();demoFixtures.connection='disabled';new Function(js)();walk(name);}}
 finally{hmiStringOverride=null;resetDemoState();demoFixtures.connection='disabled';render();}
 return JSON.stringify(found);
})()`;

// Theme and Language cards: information while there is one option; with a second
// theme and language (injected here) they become choices that preview at once,
// and Discard restores the saved ones.
const PRESENTATION_CHOICE = `(()=>{
 const cards=()=>[...document.querySelectorAll('#content .card')],find=label=>cards().find(c=>c.querySelector('.card-label').textContent.includes(label));
 resetDemoState();switchMain('settings');tab='display';render();
 const single=[find('Language').tagName,find('Theme').tagName].join(',');
 HMI_THEMES.push({id:'probe',name:'UI_LAB_SETTINGS_DARK'});HMI_LANGUAGES.push({tag:'xx',name:'Pseudo'});HMI_STRINGS.xx={UI_LAB_SETTINGS_LANGUAGE:'Sprache'};
 try{render();const multiple=[find('Language').tagName,find('Theme').tagName].join(',');
  find('Language').click();[...document.querySelectorAll('#message-body .choice-grid button')].find(b=>b.textContent==='Pseudo').click();
  const language=document.querySelector('.screen').lang+':'+!!find('Sprache');
  find('Theme').click();[...document.querySelectorAll('#message-body .choice-grid button')].find(b=>!b.classList.contains('chosen')).click();
  const theme=document.documentElement.dataset.hmiTheme;
  [...document.querySelectorAll('#content button')].find(b=>b.textContent===t('UI_LAB_SETTINGS_DISCARD')).click();
  return [single,multiple,language,theme,document.querySelector('.screen').lang,document.documentElement.dataset.hmiTheme].join('|');}
 finally{HMI_THEMES.pop();HMI_LANGUAGES.pop();delete HMI_STRINGS.xx;resetDemoState();render();}
})()`;

withDemoPage({profile: 'p1-browser-profile-durable', debugPort: 9241}, async ({evaluate, waitFor, call, exceptions}) => {
    assert.strictEqual(await evaluate('document.title'), 'Furnace HMI Web Demo');
    // Demo page: the website logo in its own colours is the tab icon and the bar mark; an intro
    // (logo, company, product, status) covers the page until it ends or is skipped; a development
    // watermark stays over the page without taking input.
    assert.strictEqual(await evaluate('(()=>{const l=document.querySelector("link[rel=icon]");const h=l?decodeURIComponent(l.href):"";return h.startsWith("data:image/svg+xml")&&h.includes("#34393c")&&h.includes("#566e7e")})()'), true);
    assert.strictEqual(await evaluate('document.querySelector(".site-brand svg [fill=\'#34393c\']") !== null'), true);
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#demo-intro .intro-mark > div")].map(e => e.textContent).join("|")'), 'Telamorph|HMI Demo V2|Work in progress');
    await evaluate('skipDemoIntro()');
    await waitFor('!document.getElementById("demo-intro")');
    // One development note, in the page footer below the HMI; the bar pill says Work in progress.
    assert.strictEqual(await evaluate('(()=>{const w=document.querySelectorAll(".dev-watermark");return w.length===1&&!!w[0].closest(".demo-foot")&&/Software in development/.test(w[0].textContent)&&document.querySelector(".live-pill").textContent==="Work in progress"})()'), true);
    // Demo page: website bar, one control panel with its sections, ten scenarios (no Door opened).
    assert.deepStrictEqual(await evaluate('[...document.querySelectorAll(\'.site-actions a\')].map(a => a.href)'), ['https://telamorph.com/industrial.html', 'https://telamorph.com/contact.html?type=industrial']);
    assert.strictEqual(await evaluate('[...document.querySelectorAll(\'.panel-heading\')].map(h => h.textContent).join(\'|\')'), 'Screen|Playback|Scenarios|On-screen keyboards|Program library');
    assert.strictEqual(await evaluate('document.querySelectorAll(\'.scenario-item\').length'), 10);
    assert.strictEqual(await evaluate('!document.querySelector("[data-scenario=door-open]")'), true);
    assert.strictEqual(await evaluate('document.querySelector(\'#demo-speed [aria-pressed="true"]\').dataset.value'), '300');
    assert.strictEqual(await evaluate('document.getElementById(\'next-stage\').disabled && !document.getElementById(\'start-example\').hidden'), true);
    // A screen-size change draws the page again: Quick launch keeps only what fits the new size
    // (it used to keep the taller size's programs, clipped) and gets them back on the taller size.
    const quickCount = 'document.querySelectorAll(".quick-launch .quick-item").length';
    const quickFits = '(()=>{const q=document.querySelector(".quick-launch");return q.scrollHeight<=q.clientHeight+1})()';
    await evaluate('window.savedQuick=[[...programFavourites],[...demoRecent]];setDemoSize("800x640");programCatalogue.forEach(p=>programFavourites.add(p.id));demoRecent.splice(0,demoRecent.length,...programCatalogue.map(p=>p.id));mainPage="home";render()');
    const tallQuick = await evaluate(quickCount);
    await evaluate('setDemoSize("800x480")');
    assert.strictEqual(await evaluate(quickFits), true);
    assert.ok(await evaluate(quickCount) <= tallQuick);
    await evaluate('setDemoSize("800x640")');
    assert.strictEqual(await evaluate(quickCount), tallQuick);
    await evaluate('programFavourites.clear();savedQuick[0].forEach(id=>programFavourites.add(id));demoRecent.splice(0,demoRecent.length,...savedQuick[1]);setDemoSize("800x480")');
    // Program library: three epoxy programs, or none; programs the operator creates stay listed either way.
    assert.strictEqual(await evaluate('visiblePrograms().map(p => p.name).join("|")'), 'Epoxy system 1|Epoxy system 2|Epoxy system 3');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#demo-library button")].map(b => b.textContent).join("|")'), '3 programs|No programs');
    // A new program: one stage, a name, Save. As on the screens (M21-8), Programs is shown with the
    // controller's "Program saved"; it is listed, starts and runs like a library program, survives the
    // library being switched off, and Delete removes it from the library and Recent programs.
    await evaluate('mainPage="programs";programRoute="library";render();openProgramEditor(-1);programEditor.name="Customer cure A";addProgramStage()');
    // The Heating duration is the controller's plan: the stage and the program are saved with its answers.
    await waitFor('programCheck.answer !== null', 40);
    await evaluate('saveStageEditor()');
    await waitFor('mainPage === "program-editor" && programCheck.answer !== null', 40);
    await evaluate('saveProgramEditor()');
    await waitFor('!controller.pending && mainPage === "programs" && programRoute === "library" && document.getElementById("message").open');
    assert.strictEqual(await evaluate('document.getElementById("message-title").textContent'), 'Program saved');
    await evaluate('document.getElementById("message").close();openProgram(selectedProgram)');
    await waitFor('mainPage === "programs" && programRoute === "detail"');
    assert.strictEqual(await evaluate('(()=>{const p=programCatalogue[selectedProgram];return p.name==="Customer cure A"&&!p.library&&p.count===1&&p.stages[0].target===120&&document.querySelector(".program-toolbar h2").textContent==="Customer cure A"})()'), true);
    const created = await evaluate('selectedProgram');
    // A one-stage program reads "1 stage" on its card and in its Start dialog (M21-7d, as the LVGL screens).
    await evaluate('mainPage="programs";programRoute="library";render()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll(".program-card")].find(c => c.textContent.includes("Customer cure A")).querySelector(".program-summary span").textContent'), '1 stage');
    await evaluate('confirmStart(' + created + ')');
    assert.match(await evaluate('document.getElementById("message-text").textContent'), /^1 stage · /);
    await evaluate('document.getElementById("message").close()');
    await evaluate('demoFixtures.program="empty";render()');
    assert.strictEqual(await evaluate('visiblePrograms().map(p => p.name).join("|")'), 'Customer cure A');
    await evaluate('demoFixtures.program="full";startDemo()');
    await waitFor('!!demoRun && mainPage === "running"');
    assert.strictEqual(await evaluate('demoRun.program.name + "|" + demoRecent[0]'), 'Customer cure A|' + created);
    // Stop during heating: the run is cut where it stands and cools automatically on Running, with
    // Start again (the same program from the start) and Return Home in place of Pause and Stop.
    await evaluate('advanceDemo(40);stopDemo()');
    assert.strictEqual(await evaluate('demoRun.stopped+"|"+demoRun.phase+"|"+demoRun.program.minutes+"|"+mainPage+"|"+[...document.querySelectorAll(".run-controls>button")].map(b=>b.textContent).join(",")+"|"+document.querySelector(".run-title span").textContent'), 'true|cooling|40|running|Start again,Return Home|Stopped · automatic cooling');
    assert.strictEqual(await evaluate('(()=>{const before=demoRun.coolingTemperature;advanceDemo(10);return demoRun.coolingTemperature<before&&demoRun.coolingElapsed===10})()'), true);
    await evaluate('[...document.querySelectorAll(".run-controls>button")].find(b=>b.textContent==="Start again").click()');
    await waitFor('!controller.pending && !!demoRun && !demoRun.stopped && demoRun.phase === "curing"');
    // Every run starts from the measured temperature (M21-7d-2 review): the ramp to 120 C is shorter from the warm furnace.
    assert.strictEqual(await evaluate('demoRun.elapsed+"|"+demoRun.program.name+"|"+(demoRun.program.startC>30)+"|"+(demoRun.program.minutes===Math.ceil(Math.floor(((1200-demoRun.program.startC*10)*60+9)/10)/60))'), '0|Customer cure A|true|true');
    // Return Home leaves the stopped run cooling: navigation never ends the final cooling (Phase 21 M21-2b).
    await evaluate('stopDemo();[...document.querySelectorAll(".run-controls>button")].find(b=>b.textContent==="Return Home").click()');
    assert.strictEqual(await evaluate('demoRun!==null&&demoRun.stopped&&demoRun.phase==="cooling"&&mainPage==="home"'), true);
    // Once the cooling has ended, Return Home closes the run.
    await evaluate('advanceDemo(2000);leaveFaultedRun()');
    assert.strictEqual(await evaluate('demoRun===null&&mainPage==="home"'), true);
    await evaluate('mainPage="programs";programRoute="detail";selectedProgram=' + created + ';render();deleteProgram(' + created + ')');
    await waitFor('!controller.pending && document.getElementById("message").open');
    assert.strictEqual(await evaluate('programCatalogue[' + created + '].deleted && !visiblePrograms().some(p => p.id === ' + created + ') && !demoRecent.includes(' + created + ') && document.getElementById("message-title").textContent'), 'Program deleted');
    await evaluate('document.getElementById("message").close();mainPage="home";render()');
    // The simulated controller answers a Start as the controller does (M21-7d-2). Stopped at 70 min in the 90 C Hold,
    // Start again is proposed at the Hold (stage 2) with the skipped ramp named; the panel does not close by itself,
    // Cancel start ends it and the stopped run keeps cooling, Confirm start runs from the Hold. The demo clock is held
    // so the furnace does not cool between the steps (below 90 C the first ramp would start at once).
    const messageText = 'document.getElementById("message-text").textContent';
    await evaluate('demoFrozen=true;beginDemoRun(2,70);stopDemo()');
    await evaluate('[...document.querySelectorAll(".run-controls>button")].find(b=>b.textContent==="Start again").click()');
    await waitFor('!controller.pending && document.getElementById("message").open');
    assert.strictEqual(await evaluate('document.getElementById("message-title").textContent'), 'Start Epoxy system 3?');
    assert.strictEqual(await evaluate(messageText), 'The furnace is at 90.0 °C. The run starts at stage 2.Skipped: stage 1, Heating to 90.0 °C.' +
      'Curing takes about 405 min by the controller\'s estimate.The treatment will be incomplete.');
    assert.strictEqual(await evaluate('(()=>{const m=document.getElementById("message");m.dispatchEvent(new Event("cancel",{cancelable:true}));return m.open})()'), true);
    await evaluate('[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Cancel start").click()');
    assert.strictEqual(await evaluate('!document.getElementById("message").open&&startProposal===null&&demoRun.stopped&&demoRun.phase==="cooling"'), true);
    // Confirm evaluates the live data first. Cooled to 85 C meanwhile: the first ramp is proposed now, shown with why.
    const startAgain = '[...document.querySelectorAll(".run-controls>button")].find(b=>b.textContent==="Start again").click()';
    const confirmStart = '[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Confirm start").click()';
    await evaluate(startAgain);
    await waitFor('!controller.pending && document.getElementById("message").open');
    // Verifies REQ-FUN-018 / REQ-FUN-021, TEST-011. Recovery requires a fresh tap.
    await evaluate('setLinkLost(true);confirmProposal()');
    assert.strictEqual(await evaluate(messageText + '.startsWith(t("UI_LAB_ALERT_LINK_LOST_DETAIL"))'), true);
    assert.strictEqual(await evaluate('proposalShown()&&document.querySelector("#message-actions .primary").disabled&&demoRun.stopped&&!controller.pending'), true);
    await evaluate('setLinkLost(false)');
    assert.strictEqual(await evaluate('proposalShown()&&!document.querySelector("#message-actions .primary").disabled&&demoRun.stopped&&!controller.pending'), true);
    await evaluate('window.heldTemperature=demoRun.coolingTemperature;demoRun.coolingTemperature=85;' + confirmStart);
    assert.strictEqual(await evaluate('document.getElementById("message").open&&startProposal.revision===2&&startProposal.stage===0&&' + messageText + '.startsWith("The furnace is at 85.0 °C. The run starts at stage 1.")&&' + messageText + '.endsWith("The proposal changed meanwhile. Check the new one.")'), true);
    // The temperature lost before Confirm: the proposal is withdrawn with the reason, nothing starts.
    await evaluate('demoFixtures.device="unavailable";' + confirmStart);
    assert.strictEqual(await evaluate('document.getElementById("message-title").textContent+"|"+' + messageText + '+"|"+(startProposal===null)+"|"+demoRun.stopped'), 'Start proposal withdrawn|The furnace temperature is not valid. Start again for a new proposal.|true|true');
    // Escape works again on other dialogs once no proposal is shown.
    assert.strictEqual(await evaluate('(()=>{const m=document.getElementById("message");m.dispatchEvent(new Event("cancel",{cancelable:true}));return !proposalShown()})()'), true);
    await evaluate('document.getElementById("message").close();demoFixtures.device="current";demoRun.coolingTemperature=heldTemperature;render()');
    await evaluate(startAgain);
    await waitFor('!controller.pending && document.getElementById("message").open');
    await evaluate('[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Confirm start").click()');
    await waitFor('!controller.pending && !!demoRun && !demoRun.stopped && demoRun.phase === "curing"');
    assert.strictEqual(await evaluate('demoRun.program.stages.length+"|"+demoRun.program.stages[0].kind+"|"+demoRun.program.startC+"|"+demoRun.elapsed'), '5|Hold|90|0');
    // Stopped in the 180 C Hold: no stage of the first program can start, refused with the controller's reason.
    await evaluate('stopDemo();beginDemoRun(2,400);stopDemo()');
    assert.strictEqual(await evaluate('answerStart(0)'), false);
    assert.strictEqual(await evaluate('document.getElementById("message-title").textContent+"|"+' + messageText), 'Start not accepted|No stage of the program can start at the present temperature.');
    await evaluate('document.getElementById("message").close();demoFrozen=false;advanceDemo(3000);leaveFaultedRun();demoFrozen=true');
    // The labs' 12 h advisory duration: a longer program is saved only with Save anyway (Cancel saves nothing), and
    // its Start asks to accept the duration.
    await evaluate('window.savedProgram=structuredClone(programCatalogue[0]);mainPage="programs";programRoute="detail";selectedProgram=0;render();openProgramEditor(0);programEditor.stages[3].minutes=780;render()');
    await waitFor('programCheck.answer !== null', 40);
    await evaluate('saveProgramEditor()');
    assert.strictEqual(await evaluate('document.getElementById("message-title").textContent+"|"+' + messageText), 'Longer than advised|The controller estimates the curing at 1024 min, longer than its advisory duration. Save it anyway?');
    await evaluate('[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Cancel").click()');
    assert.strictEqual(await evaluate('!document.getElementById("message").open&&programCatalogue[0].stages[3].minutes!==780&&!!programEditor'), true);
    await evaluate('saveProgramEditor();[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Save anyway").click()');
    await waitFor('!controller.pending && programCatalogue[0].stages[3].minutes === 780');
    await evaluate('selectedProgram=0;startDemo()');
    await waitFor('!controller.pending && document.getElementById("message").open');
    assert.match(await evaluate(messageText), /longer than the recommended 720 min \(at most 2880 min\)\. Confirming accepts 1020 min\.$/);
    await evaluate('[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Confirm start").click()');
    await waitFor('!controller.pending && !!demoRun && demoRun.phase === "curing"');
    await evaluate('stopDemo();demoFrozen=false;advanceDemo(3000);leaveFaultedRun();programCatalogue[0]=savedProgram;mainPage="home";render()');
    assert.strictEqual(await evaluate('demoRun===null&&mainPage==="home"'), true);
    // Maintenance: a task card opens its details with a corner X (closes, nothing else) and Maintenance done,
    // which the controller records: the task starts a new interval, its last baseline is today, and the record
    // leads Service history and Last service.
    await evaluate('switchMain("device","maintenance");[...document.querySelectorAll("#content .card")].find(c=>c.textContent.includes("Inspect filter")).click()');
    assert.strictEqual(await evaluate('(()=>{const m=document.getElementById("message");return m.open&&!!m.querySelector(".dialog-close .icon")&&[...document.querySelectorAll("#message-actions button")].map(b=>b.textContent).join("|")})()'), 'Maintenance done');
    await evaluate('document.querySelector("#message .dialog-close").click()');
    await waitFor('!document.getElementById("message").open && !document.querySelector("#message .dialog-close")');
    await evaluate('[...document.querySelectorAll("#content .card")].find(c=>c.textContent.includes("Inspect filter")).click();[...document.querySelectorAll("#message-actions button")][0].click()');
    await waitFor('!controller.pending && document.getElementById("message").open');
    assert.strictEqual(await evaluate('document.getElementById("message-title").textContent'), 'Maintenance recorded');
    assert.strictEqual(await evaluate('(()=>{const task=deviceCatalogue.find(p=>p.id==="air_filter").tasks[0];return task.state+"|"+task.remaining+"|"+(task.last===shortDate(clockNow()))+"|"+serviceHistory[0].title})()'), 'ok|Next in 500 h|true|Air filter / Inspect filter');
    await evaluate('document.getElementById("message").close();switchMain("device","overview")');
    assert.ok(await evaluate('[...document.querySelectorAll("#content .card")].some(c=>c.textContent.includes("Air filter / Inspect filter"))'));
    // Device info: five cards (no Controller link); Support spans two columns and opens the QR code
    // (the generated mask in qr-ink on a qr-plate) with the corner X as its only way out.
    await evaluate('switchMain("device","info")');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .card .card-label")].map(e=>e.textContent).join("|")'), 'Model|HMI firmware|Controller firmware|Component catalogue|Support');
    await evaluate('[...document.querySelectorAll("#content .card")].find(c=>c.textContent.includes("telamorph.com")).click()');
    assert.strictEqual(await evaluate('(()=>{const code=document.querySelector("#message .support-qr-code"),style=code&&getComputedStyle(code);return !!style&&/data:image\\/png/.test(style.maskImage||style.webkitMaskImage)&&code.getBoundingClientRect().width>150&&!!document.querySelector("#message .dialog-close")&&!document.querySelector("#message-actions button")})()'), true);
    await evaluate('document.querySelector("#message .dialog-close").click()');
    await waitFor('!document.getElementById("message").open && !document.querySelector("#message .support-qr")');
    await evaluate('switchMain("home")');
    // Date format: a choice of five on Date & time; dates follow the edited format (the clock card and the log).
    await evaluate('switchMain("settings");tab="time";render()');
    const cardValue = label => '[...document.querySelectorAll("#content .card")].find(c=>c.querySelector(".card-label").textContent.includes("' + label + '")).querySelector(".card-value, strong").textContent';
    assert.strictEqual(await evaluate(cardValue('Date format')), await evaluate('dateText(clockNow(),"text")'));
    await evaluate('[...document.querySelectorAll("#content .card")].find(c=>c.textContent.includes("Date format")).click()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#message-body .choice-grid button")].length'), 5);
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#message-body .choice-grid button")].every(b=>b.scrollWidth<=b.clientWidth&&b.getClientRects().length===1&&b.offsetHeight<70)'), true);
    await evaluate('[...document.querySelectorAll("#message-body .choice-grid button")][4].click()');
    assert.match(await evaluate(cardValue('Date format')), /^\d{4}-\d{2}-\d{2}$/);
    assert.ok(await evaluate('clockDateText(clockNow()).endsWith(dateText(clockNow(),"iso"))'));
    await evaluate('saved={...candidate};render()');
    // Settings > System: Delete programs removes every program after one confirmation naming them (a single
    // program is deleted from its details); Reset (date & time formats) restores the default date format.
    await evaluate('tab="system";render();deletePrograms()');
    assert.strictEqual(await evaluate('document.getElementById("message-title").textContent+"|"+[...document.querySelectorAll("#message-actions button")].map(b=>b.textContent).join(",")'), 'Delete all 3 programs?|Cancel,Delete all');
    assert.match(await evaluate('document.getElementById("message-text").textContent'), /^Epoxy system 1, Epoxy system 2, Epoxy system 3\. /);
    await evaluate('[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Delete all").click()');
    await waitFor('!controller.pending && document.getElementById("message-title").textContent === "Programs deleted"');
    assert.strictEqual(await evaluate('visiblePrograms().length'), 0);
    await evaluate('document.getElementById("message").close();resetScopes();[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Date & time formats").click()');
    await evaluate('[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Reset preferences").click()');
    assert.strictEqual(await evaluate('saved.dateFormat+"|"+candidate.dateFormat'), 'text|text');
    await evaluate('document.getElementById("message").close();[0,1,2].forEach(id=>programCatalogue[id].deleted=false);switchMain("home")');
    // Below the wide layout the panel is a side menu opened from the bar; the page is one window tall.
    assert.strictEqual(await evaluate('(()=>{const s=document.getElementById(\'demo-shell\');return s.classList.contains(\'uses-drawer\')&&s.classList.contains(\'fits-view\')&&getComputedStyle(document.getElementById(\'bar-controls\')).display!==\'none\'&&document.documentElement.scrollHeight<=innerHeight})()'), true);
    await call('Emulation.setDeviceMetricsOverride', {width: 1600, height: 900, deviceScaleFactor: 1, mobile: false});
    await sleep(300);
    // Wide desktop: panel beside the floating screen (no frame ring), scenarios listed, no page scroll.
    const sectionOrder = '[...document.querySelectorAll(\'#control-panel > .panel-section\')].sort((a,b)=>a.getBoundingClientRect().top-b.getBoundingClientRect().top).map(e=>e.classList[1]).join(\'|\')';
    assert.strictEqual(await evaluate('(()=>{const s=document.getElementById(\'demo-shell\'),p=document.getElementById(\'control-panel\').getBoundingClientRect(),f=document.getElementById(\'viewport-frame\').getBoundingClientRect();return !s.classList.contains(\'uses-drawer\')&&p.left>=f.right&&getComputedStyle(document.querySelector(\'.scenario-list\')).display!==\'none\'&&!/0px 0px 0px 9px/.test(getComputedStyle(document.querySelector(\'.screen\')).boxShadow)&&document.documentElement.scrollHeight<=innerHeight})()'), true);
    assert.strictEqual(await evaluate(sectionOrder), 'panel-screen|panel-playback|panel-scenarios|panel-keyboards|panel-library');
    await call('Emulation.setDeviceMetricsOverride', {width: 390, height: 844, deviceScaleFactor: 1, mobile: true});
    await sleep(300);
    // Mobile side menu: the same order, scenarios listed (not folded).
    await evaluate('document.getElementById(\'bar-controls\').click()');
    await sleep(400);
    assert.strictEqual(await evaluate(sectionOrder), 'panel-screen|panel-playback|panel-scenarios|panel-keyboards|panel-library');
    assert.strictEqual(await evaluate('getComputedStyle(document.querySelector(\'.scenario-list\')).display!==\'none\'&&!document.querySelector(\'.panel-toggle\')'), true);
    await evaluate('document.getElementById(\'drawer-close\').click()');
    await call('Emulation.setDeviceMetricsOverride', {width: 1024, height: 720, deviceScaleFactor: 1, mobile: false});
    await sleep(300);
    assert.strictEqual(await evaluate('(()=>{const p=programCatalogue;return p.filter(x=>x.library).length===3&&Math.max(...p.map(x=>x.maximum))<=180&&Math.max(...p.flatMap(x=>x.stages.map(s=>s.target)))<=180&&Math.max(...p.flatMap(x=>x.stages.map(s=>Math.abs(s.rateTenths))))<=30})()'), true);
    await evaluate('document.querySelector(\'#demo-speed [data-value="60"]\').click()');
    assert.strictEqual(await evaluate('demoSpeed + \'|\' + document.querySelector(\'#demo-speed [aria-pressed="true"]\').dataset.value'), '60|60');
    await evaluate('document.getElementById(\'try-text-keyboard\').click()');
    assert.strictEqual(await evaluate('!document.getElementById(\'touch-keyboard\').hidden'), true);
    /* Names: the controller's 31 characters, counted by character (M21-7b, LVGL parity). */
    assert.strictEqual(await evaluate('document.getElementById(\'keyboard-input\').maxLength'), 31);
    assert.strictEqual(await evaluate('document.querySelectorAll(\'#touch-keyboard .keyboard-row\')[0].textContent'), '1234567890');
    assert.strictEqual(await evaluate('document.querySelectorAll(\'#touch-keyboard .keyboard-row\').length'), 4);
    assert.strictEqual(await evaluate('[...document.querySelectorAll(\'#touch-keyboard button\')].some(key => key.textContent === \'#+=\' || key.textContent === \'Symbols\')'), false);
    /* WI-H10: the Cyrillic layout is a configuration, off by default: no switch key. */
    assert.strictEqual(await evaluate('CYRILLIC_KEYBOARD'), false);
    assert.strictEqual(await evaluate('document.querySelectorAll(\'#touch-keyboard .layout-key\').length'), 0);
    await evaluate('[...document.querySelectorAll(\'#touch-keyboard button\')].find(key => key.textContent === \'1\').click()');
    await evaluate('[...document.querySelectorAll(\'#touch-keyboard button\')].find(key => key.textContent === \'q\').click()');
    await evaluate('[...document.querySelectorAll(\'#touch-keyboard .keyboard-row\')[3].querySelectorAll(\'button\')][0].click()');
    await evaluate('[...document.querySelectorAll(\'#touch-keyboard button\')].find(key => key.textContent === \'Q\').click()');
    await sleep(1200);
    assert.strictEqual(await evaluate('document.getElementById(\'keyboard-input\').value'), '1qQ');
    assert.strictEqual(await evaluate('!document.getElementById(\'touch-keyboard\').hidden'), true);
    await evaluate('closeTouchKeyboard()');
    await evaluate('document.getElementById(\'start-example\').click()');
    await sleep(300);
    assert.strictEqual(await evaluate('!document.getElementById(\'next-stage\').disabled && document.getElementById(\'start-example\').hidden'), true);
    const beforeAutomatic = await evaluate('demoRun.elapsed');
    await sleep(1100);
    assert.strictEqual(await evaluate('demoRun.elapsed > ' + beforeAutomatic), true);
    assert.strictEqual(await evaluate('(()=>{const line=document.querySelector(\'.run-line\'),items=[...line.querySelectorAll(\'.run-reading\')],tops=new Set(items.map(i=>Math.round(i.getBoundingClientRect().top)));return items.map(i=>i.querySelector(\'small\').textContent).join(\'|\')===\'Elapsed|Remaining|Current °C|Target °C|Est. power kW\'&&tops.size===1&&line.scrollWidth<=line.clientWidth+1})()'), true);
    // Verifies: REQ-FUN-014, REQ-NFR-007. Keep the estimate in the heading only.
    const checkPower = async selector => {
      const row = await evaluate('(()=>{const strip=document.querySelector(' + JSON.stringify(selector) +
        '),items=[...strip.querySelectorAll(".run-reading")];return {labels:items.map(i=>i.querySelector("small").textContent),' +
        'extra:[...strip.querySelectorAll("*")].some(e=>e.textContent.trim()==="Estimate")}})()');
      assert.strictEqual(row.extra, false);
      assert.strictEqual(row.labels.filter(label => label === 'Est. power kW').length, 1);
      return row.labels;
    };
    await checkPower('.run-line');
    // Playback: next/previous stage move between stage starts; Pause freezes the simulation clock.
    await evaluate('document.getElementById(\'next-stage\').click()');
    const stageAfterNext = await evaluate('runStage()');
    assert.strictEqual(await evaluate('demoRun.elapsed === stageStartsOf(demoRun.program)[runStage()]'), true);
    await evaluate('document.getElementById(\'stage-previous\').click()');
    assert.strictEqual(await evaluate('runStage()'), stageAfterNext - 1);
    await evaluate('document.getElementById(\'playback-toggle\').click()');
    assert.strictEqual(await evaluate('document.getElementById(\'playback-toggle\').getAttribute(\'aria-pressed\') + \'|\' + demoFrozen'), 'true|true');
    const frozenAt = await evaluate('demoRun.elapsed');
    await sleep(1100);
    assert.strictEqual(await evaluate('demoRun.elapsed'), frozenAt);
    await evaluate('document.getElementById(\'playback-toggle\').click()');

    // Automatic cooling keeps one line: curing Elapsed plus cooling time and its estimate only.
    await evaluate('demoRun.phase=\'cooling\';demoRun.coolingElapsed=17;demoRun.coolingRemaining=25;demoRun.coolingTemperature=102;render()');
    assert.strictEqual(await evaluate('(()=>{const line=document.querySelector(\'.run-line\'),labels=[...line.querySelectorAll(\'.run-reading small\')].map(x=>x.textContent);return labels.join(\'|\')===\'Elapsed|Cooling|Est. remaining|Current °C|Target °C\'&&!document.querySelector(\'#content .cooling-summary\')&&line.scrollWidth<=line.clientWidth+1})()'), true);
    // Stop during automatic cooling marks the run stopped. Return Home leaves it cooling (navigation never
    // ends the final cooling, Phase 21 M21-2b); once the cooling has ended, Return Home closes it.
    await evaluate('stopDemo()');
    assert.strictEqual(await evaluate('demoRun.stopped&&[...document.querySelectorAll(".run-controls>button")].map(b=>b.textContent).join(",")'), 'Start again,Return Home');
    await evaluate('leaveFaultedRun()');
    assert.strictEqual(await evaluate('demoRun!==null&&demoRun.phase==="cooling"&&mainPage==="home"'), true);
    await evaluate('advanceDemo(2000);leaveFaultedRun()');
    assert.strictEqual(await evaluate('demoRun===null'), true);
    await evaluate('switchMain(\'manual\')');
    assert.strictEqual(await evaluate('mainPage'), 'manual');
    // Without a live measured temperature Manual forecasts nothing (Phase 21 M21-2b, as the LVGL screens).
    await evaluate('setLinkLost(true);render()');
    await sleep(400); // the graph is drawn by its resize observer
    assert.strictEqual(await evaluate('document.querySelectorAll(\'.manual-graph svg line\').length>0'), true);
    assert.strictEqual(await evaluate('(()=>{const strip=document.querySelector(\'.manual-readings\');return !!strip&&strip.textContent.includes(\'Unknown\')&&document.querySelectorAll(\'.manual-graph svg polyline\').length===0&&document.querySelectorAll(\'.manual-graph svg circle\').length===0})()'), true);
    await evaluate('setLinkLost(false);if(document.getElementById(\'message\').open)document.getElementById(\'message\').close();render()');
    await sleep(400);
    assert.strictEqual(await evaluate('document.querySelectorAll(\'.manual-graph svg polyline\').length>0'), true);
    assert.strictEqual(await evaluate('document.querySelector(\'.header h1\').textContent'), 'Manual mode');
    assert.strictEqual(await evaluate('!!document.getElementById(\'top-light\')'), true);
    const lightBounds = await evaluate('(()=>{const light=document.getElementById(\'top-light\'),target=light.getBoundingClientRect(),screen=document.querySelector(\'.screen\').getBoundingClientRect();return {height:target.height,width:target.width,screen:screen.width,tag:light.tagName}})()');
    assert(lightBounds.height >= 12 && lightBounds.width >= lightBounds.screen - 2 && lightBounds.tag === 'BUTTON', JSON.stringify(lightBounds));
    await evaluate('document.getElementById(\'top-light\').click()');
    await sleep(300);
    assert.strictEqual(await evaluate('controller.light && document.getElementById(\'top-light\').classList.contains(\'light-on\')'), true);
    const manualLayout = await evaluate('(()=>{const graph=document.querySelector(\'.manual-graph\'),card=document.querySelector(\'.manual-graph .program-graph\'),controls=document.querySelector(\'.manual-controls\');return {display:getComputedStyle(graph).display,card:card.getBoundingClientRect().height,graph:graph.getBoundingClientRect().height,controls:controls.getBoundingClientRect().height}})()');
    assert(manualLayout.display === 'flex' && manualLayout.card > manualLayout.graph * .7 && manualLayout.graph >= manualLayout.controls * 2, JSON.stringify(manualLayout));
    // The Manual graph must be drawn at its own layout size (1:1), never stretched to fit.
    const manualScale = await evaluate('(()=>{const svg=document.querySelector(\'.manual-graph svg\'),box=svg.viewBox.baseVal;return {viewWidth:box.width,viewHeight:box.height,width:svg.clientWidth,height:svg.clientHeight,aspect:svg.getAttribute(\'preserveAspectRatio\')}})()');
    assert(manualScale.aspect === null && manualScale.viewWidth > 0 && Math.abs(manualScale.viewWidth - manualScale.width) <= 1 && Math.abs(manualScale.viewHeight - manualScale.height) <= 1, JSON.stringify(manualScale));
    assert.strictEqual(await evaluate('(()=>{const controls=document.querySelector(\'.manual-controls\'),context=document.querySelector(\'.manual-readings\'),row=document.querySelector(\'.manual-control\'),controlRow=document.querySelector(\'.manual-control-row\'),stack=document.querySelector(\'.manual-control-stack\'),label=row.querySelector(\'span\'),decrease=row.querySelector(\'[aria-label^="Decrease"]\'),actions=document.querySelector(\'.manual-actions\');const labelRect=label.getBoundingClientRect(),decreaseRect=decrease.getBoundingClientRect(),controlsRect=controls.getBoundingClientRect(),contextRect=context.getBoundingClientRect(),controlRowRect=controlRow.getBoundingClientRect(),stackRect=stack.getBoundingClientRect(),actionsRect=actions.getBoundingClientRect();return !controls.contains(context)&&contextRect.bottom<=controlRowRect.top&&decreaseRect.width>=48&&decreaseRect.height>=56&&actionsRect.left<stackRect.left&&controlsRect.bottom-actionsRect.bottom<=13})()'), true);
    await evaluate('document.querySelector(\'[aria-label="Increase Target temperature"]\').click()');
    assert.strictEqual(await evaluate('manualDraft.target'), 121);
    await evaluate('[...document.querySelectorAll(\'#content button\')].find(button => button.textContent === \'Start\').click()');
    await sleep(300);
    assert.deepStrictEqual((await checkPower('.manual-readings')).slice(-4),
      ['Current °C', 'Setpoint °C', 'Heater demand', 'Est. power kW']);
    await evaluate('[...document.querySelectorAll(\'#content button\')].find(button => button.textContent === \'121\').click()');
    await sleep(1200);
    assert.strictEqual(await evaluate('!document.getElementById(\'touch-keyboard\').hidden'), true);
    // Layout pixels (not on-screen pixels): the demo scales the HMI to fit the window.
    const manualGraphBounds = await evaluate('(()=>{const graph=document.querySelector(\'.manual-graph\'),card=graph.querySelector(\'.program-graph\'),svg=card.querySelector(\'svg\'),rect=o=>({width:o.offsetWidth??o.clientWidth,height:o.offsetHeight??o.clientHeight});return {graph:rect(graph),card:rect(card),svg:rect(svg)}})()');
    assert.strictEqual(manualGraphBounds.card.width >= manualGraphBounds.graph.width - 1 && manualGraphBounds.svg.width >= manualGraphBounds.card.width - 18 && manualGraphBounds.svg.height >= manualGraphBounds.card.height - 40, true);
    assert.strictEqual(await evaluate('(()=>{const labels=[...document.querySelectorAll(\'.manual-graph svg text\')].map(label=>label.textContent);return labels.includes(\'180 °C\')&&labels.includes(\'0 °C\')})()'), true);
    await evaluate('closeTouchKeyboard(false)');
    assert.strictEqual(await evaluate('demoRun.mode'), 'manual');
    assert.strictEqual(await evaluate('mainPage'), 'manual-running');
    await evaluate('document.querySelector(\'[aria-label="Decrease Rate"]\').click()');
    await sleep(300);
    assert.strictEqual(await evaluate('demoRun.rate'), 1.9);
    // At 48 h (as after Stop) the controller cools automatically: the session stays on screen with cooling
    // readings, the steppers off, and Exit / Start new; the temperature falls; Start new keeps target and rate.
    await evaluate('advanceDemo(controllerLimits().maxCuringMinutes)');
    assert.strictEqual(await evaluate('demoRun.phase + "|" + mainPage'), 'cooling|manual-running');
    assert.strictEqual(await evaluate('[...document.querySelectorAll(".manual-actions button")].map(b=>b.textContent).join("|")'), 'Exit|Start new');
    assert.strictEqual(await evaluate('(()=>{const s=document.querySelector(".manual-readings");return s.querySelector(".manual-state").textContent+"|"+[...s.querySelectorAll(".run-reading small")].map(e=>e.textContent).join(",")+"|"+[...document.querySelectorAll(".manual-control button")].every(b=>b.disabled)})()'), 'Cooling|Elapsed,Cooling,Est. remaining,Current °C,Target °C|true');
    // A demo-clock tick may come before this step: the step's own 20 minutes are measured.
    assert.strictEqual(await evaluate('(()=>{const before=demoRun.temperature,elapsed=demoRun.coolingElapsed;advanceDemo(20);return demoRun.temperature<before&&demoRun.coolingElapsed===elapsed+20&&switchMain("home")===undefined&&mainPage==="manual-running"})()'), true);
    await evaluate('[...document.querySelectorAll(".manual-actions button")].find(b=>b.textContent==="Start new").click()');
    assert.strictEqual(await evaluate('demoRun===null&&mainPage==="manual"&&manualDraft.target===121&&manualDraft.rate===1.9&&deviceLog.some(e=>e.type==="manual-stopped")'), true);

    await evaluate('switchMain(\'programs\')');
    await evaluate('programRoute=\'detail\';selectedProgram=0;render()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll(\'.program-fact-row .program-fact span\')].map(x=>x.textContent).join(\'|\')'), 'Stages|Max. °C');
    await evaluate('[...document.querySelectorAll(\'#content button\')].find(button => button.textContent === \'View stages\').click()');
    assert.strictEqual(await evaluate('document.querySelector(\'.stage-card .stage-meta\')'), null);
    // WI-A06 slice 3: the Heating duration is the controller's plan (40 C from 23.0 C at 0.3 C/min), not the stored 50 min.
    await sleep(300);
    assert.match(await evaluate('document.querySelector(\'.stage-card\').textContent'), /1[\\s\\S]*Heating[\\s\\S]*40 °C[\\s\\S]*57 min/i);
    await evaluate('programRoute=\'library\';render()');
    await evaluate('[...document.querySelectorAll(\'#content button\')].find(button => button.textContent === \'New program\').click()');
    assert.strictEqual(await evaluate('mainPage'), 'program-editor');
    // The editor shows no statistics or explanatory notes and hides the bottom navigation.
    assert.strictEqual(await evaluate('!document.querySelector(\'#content .cooling-summary,#content .cooling-note\')&&getComputedStyle(document.querySelector(\'.nav\')).display===\'none\''), true);
    await evaluate('[...document.querySelectorAll(\'#content button\')].find(button => button.textContent === \'+ Add stage\').click()');
    assert.strictEqual(await evaluate('mainPage'), 'stage-edit');
    await waitFor('programCheck.answer !== null', 40);
    await evaluate('saveStageEditor()');
    assert.strictEqual(await evaluate('mainPage+\'|\'+document.querySelectorAll(\'.stage-grid button.stage-card\').length'), 'program-editor|1');
    // Leaving with unsaved changes asks first; Discard returns to the library.
    await evaluate('[...document.querySelectorAll(\'#content button\')].find(button => button.textContent === \'Back\').click()');
    assert.strictEqual(await evaluate('document.getElementById(\'message\').open&&mainPage===\'program-editor\''), true);
    await evaluate('[...document.querySelectorAll(\'#message-actions button\')].find(button => button.textContent === \'Discard changes\').click()');
    assert.strictEqual(await evaluate('mainPage+\'|\'+(programEditor===null)'), 'programs|true');

    await evaluate('mainPage=\'device\';deviceTab=\'log\';render()');
    // Device log (M21-7c): the controller's history, newest first, filter tabs, date headings with their age,
    // pages that fit the screen. The simulated month and this session's events are shown as a controller
    // records them: runs by ID and link changes; no library change, maintenance or display setting.
    assert.strictEqual(await evaluate('[...document.querySelectorAll(".log-toolbar button")].map(b=>b.textContent).join("|")'), 'All|Programs|Alarms|Maintenance|System');
    assert.strictEqual(await evaluate('(()=>{const now=wallMinutes(clockNow()),oldest=deviceLog[deviceLog.length-1].at;return deviceLog.length>40&&now-oldest<30*1440&&deviceLog.every((e,i)=>i===0||e.at<=deviceLog[i-1].at)&&deviceLog.some(e=>e.type==="program-completed")&&deviceLog.some(e=>e.type==="alarm")})()'), true);
    assert.strictEqual(await evaluate('(()=>{const l=document.querySelector(".log-list"),first=l.firstElementChild;return first.classList.contains("log-day")&&/\\(today\\)/.test(first.textContent)&&l.scrollHeight<=l.clientHeight+1&&l.querySelectorAll(".log-row").length>=3})()'), true);
    assert.strictEqual(await evaluate('["display-started","program-saved","program-deleted","maintenance-done"].every(type=>deviceLog.some(e=>e.type===type&&e.at>=wallMinutes(clockNow())-60))'), true);
    const recent = await evaluate('simulateHistory().filter(x=>x.at>=wallMinutes(clockNow())-60).map(historyText).join("|")');
    assert.ok(recent.split('|').every(s => /^(Operator display (connected|link lost)|Run \d+: (started|stopped|completed|paused|resumed|faulted, heating stopped))$/.test(s)) &&
              recent.split('|').filter(s => /^Run \d+: started$/.test(s)).length >= 2, recent);
    assert.strictEqual(await evaluate('document.querySelector(".log-row .log-text").textContent === historyText(simulateHistory()[0])'), true);
    await evaluate('[...document.querySelectorAll(".log-toolbar button")].find(b=>b.textContent==="Alarms").click()');
    // WI-H13-c: an alarm is the run's fault and the controller's fault entry.
    assert.strictEqual(await evaluate('[...document.querySelectorAll(".log-row .log-text")].every(e=>/^(Run [0-9]+: faulted, heating stopped|(Over-temperature|Target not reached in time|Heating interlock|Temperature sensor fault): active)$/.test(e.textContent))&&document.querySelectorAll(".log-row").length>0'), true);
    // A faulted run is both a run and an alarm (owner 2026-11-20): Programs lists it too.
    assert.strictEqual(await evaluate('(()=>{const h=simulateHistory();return h.some(x=>x.code===20)&&h.filter(x=>x.code===20).every(x=>historyListed(x,"programs")&&historyListed(x,"alarms"))&&h.filter(x=>x.event===15).every(x=>historyListed(x,"system")&&!historyListed(x,"programs"))})()'), true);
    await evaluate('[...document.querySelectorAll(".log-toolbar button")].find(b=>b.textContent==="Maintenance").click()');
    assert.strictEqual(await evaluate('document.querySelector(".log-list").textContent'), 'The controller does not record maintenance yet.');
    await evaluate('logFilter="all";devicePage=0;render();document.querySelector(".log-row").click()');
    assert.match(await evaluate('document.getElementById("message-text").textContent'), /^\d+ \w+ \d{4} .+\n\n(Critical|General) log, entry \d+\nController start 42, \+\d+:\d\d:\d\d after start\n(Information|Warning|Error)\nEvent (11|15), parameters: [\d:, ]+$/);
    await evaluate('document.getElementById("message").close()');
    // WI-H13-c (owner 2026-12-01): Filters, Clear, Summary and a fault entry's details, as LVGL.
    const pick = label => evaluate(`[...document.querySelectorAll("#message-body button")].find(b=>b.textContent===${JSON.stringify(label)}).click()`);
    const footerTap = label => evaluate(`[...document.querySelectorAll(".device-footer button")].find(b=>b.textContent===${JSON.stringify(label)}).click()`);
    const apply = () => evaluate('[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Apply").click()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll(".device-footer button")].map(b=>b.textContent).slice(0,3).join("|")'), 'Filters|Summary|Refresh');
    await footerTap('Filters');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#message-body .log-filter-row strong")].map(e=>e.textContent).join("|")'), 'Severity|Controller start|Run|Period');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#message-body .log-filter-row")][1].textContent'), 'Controller startAll startsThis startStart 41');
    await pick('Error or above');
    await apply();
    assert.strictEqual(await evaluate('(()=>{const rows=[...document.querySelectorAll(".log-row")];return rows.length>0&&rows.every(r=>r.dataset.tone==="fault")&&document.querySelector(".log-filter-line span").textContent==="Showing: Error or above"})()'), true);
    await evaluate('[...document.querySelectorAll(".log-filter-line button")].find(b=>b.textContent==="Clear").click()');
    assert.strictEqual(await evaluate('document.querySelector(".log-filter-line")===null&&document.querySelectorAll(".log-row[data-tone=neutral]").length>0'), true);
    await footerTap('Filters');
    await pick('Start 41');
    await apply();
    assert.strictEqual(await evaluate('simulateHistory().filter(logListed).every(x=>x.boot===41)&&simulateHistory().some(x=>x.boot===42)&&document.querySelectorAll(".log-row").length>0'), true);
    await evaluate('logFilters={sev:0,period:0,boot:0,run:null};logKind=null;render()');
    await footerTap('Summary');
    assert.strictEqual(await evaluate('(()=>{const rows=[...document.querySelectorAll(".log-row .log-text")].map(e=>e.textContent);return rows.length>0&&rows.every(r=>/ [(]([0-9]+ times|once)[)]$/.test(r))&&rows.some(r=>/^Run: started [(][0-9]+ times[)]$/.test(r))&&/event types/.test(document.querySelector(".device-footer span").textContent)})()'), true);
    await evaluate('[...document.querySelectorAll(".log-row")].find(r=>/^Run: started/.test(r.querySelector(".log-text").textContent)).click()');
    assert.strictEqual(await evaluate('/^[0-9]+ times in the entries read[\\n]First: .+[\\n]Last: .+[\\n]Highest severity: Information$/.test(document.getElementById("message-text").textContent)'), true);
    await evaluate('[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Show entries").click()');
    assert.strictEqual(await evaluate('!logSummary&&[...document.querySelectorAll(".log-row .log-text")].every(e=>/^Run [0-9]+: started$/.test(e.textContent))&&document.querySelector(".log-filter-line span").textContent==="Showing: Run: started"'), true);
    await evaluate('logKind=null;logFilter="alarms";devicePage=0;render();[...document.querySelectorAll(".log-row")].find(r=>/: active$/.test(r.textContent)).click()');
    assert.strictEqual(await evaluate('/^Source [0-9]+, class: (critical, latched|recoverable)[\\n]Consequence: heating stopped[\\n]Recorded value: 0[\\n]Now: not a current fault[\\n][\\n]/.test(document.getElementById("message-text").textContent)'), true);
    await evaluate('document.getElementById("message").close();logFilter="all";devicePage=0;render()');
    // Health (M21-7c, WI-H13-c2): a dashboard of six sections as the controller reports it (Outputs since wire 0.18,
    // furnace WI-J12); the health thread and the watchdog are unknown, so the whole and Runtime are too.
    await evaluate('deviceTab=\'health\';render()');
    assert.strictEqual(await evaluate('(()=>{const c=document.getElementById("content"),cards=[...c.querySelectorAll(".health-sections .card")];return c.querySelector("h2").textContent+"|"+cards.length+"|"+(c.scrollHeight<=c.clientHeight)})()'), 'Controller health: Unknown|6|true');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .health-sections .card")].map(c=>c.textContent).join("|")'), 'SensorsQualifiedMeasured temperature: 24 °CMeasurement faults: None current|RuntimeUnknownHealth thread: Unknown (+1 more)Running for: 3 h 25 min|CommunicationOKLink, controller side: OKThis display: Connected, protocol 0.20|Storage & recordingOKEvery part OKTemperature trace: Every 30 s|MaintenanceService hours: 128 hController starts: 42|OutputsUnknownHeater outputs: Unknown (+1 more)');
    // A section: its parts with their decoded details; Back returns; a stale section still fits with its note.
    await evaluate('[...document.querySelectorAll("#content .health-sections .card")][1].click()');
    assert.strictEqual(await evaluate('(()=>{const c=document.getElementById("content"),rows=[...c.querySelectorAll(".health-row")];return c.querySelector("h2").textContent+"|"+rows.length+"|"+rows[2].textContent+"|"+rows[5].textContent+"|"+rows[6].textContent+"|"+(c.scrollHeight<=c.clientHeight)})()'), 'Runtime: Unknown|8|Health threadUnknownLiveness not judged, stack not measured|ConfigurationOKConfiguration valid, settings stored|Watchdog and resetUnknownNo watchdog yet, reset cause not known|true');
    assert.strictEqual(await evaluate('(()=>{demoFixtures.device="stale";render();const c=document.getElementById("content"),ok=/Last reported/.test(c.querySelector(".device-toolbar").textContent)&&c.scrollHeight<=c.clientHeight&&[...c.querySelectorAll(".health-row")].every(r=>r.dataset.tone==="neutral"||r.dataset.tone==="flat");demoFixtures.device="current";[...c.querySelectorAll("button")].find(b=>b.textContent==="Back").click();return ok+"|"+document.querySelectorAll("#content .health-sections .card").length})()'), 'true|6');
    // WI-I06: support data is neutral and never promotes the Communication card.
    await evaluate('[...document.querySelectorAll("#content .health-sections .card")][2].click()');
    assert.strictEqual(await evaluate('(()=>{const c=document.getElementById("content"),row=[...c.querySelectorAll(".health-row")].find(r=>r.textContent.includes("Controller UART"));const ok=c.scrollHeight<=c.clientHeight;[...c.querySelectorAll("button")].find(b=>b.textContent==="Back").click();return [row?.textContent,row?.dataset.tone,ok].join("|")})()'), 'Controller UART since bootRX lost 7 B, TX lost 5 B, line reports 3|flat|true');
    assert.strictEqual(await evaluate('healthRows("communication",{...simulateHealth(),uart:null},simulateConditions()).find(r=>r.name===t("HEALTH_UART")).detail'), 'Not reported');
    // Outputs (wire 0.18): the commanded heater outputs and fan, never proven without feedback.
    await evaluate('[...document.querySelectorAll("#content .health-sections .card")][5].click()');
    assert.strictEqual(await evaluate('(()=>{const rows=[...document.querySelectorAll("#content .health-row")].map(r=>r.textContent).join("|");[...document.querySelectorAll("#content button")].find(b=>b.textContent==="Back").click();return rows.replace(demoRun?"Commanded on":"Commanded off","Commanded fan")})()'), 'Heater outputsUnknownCommanded: SSR off, contactor off, 0 contactor closes, no feedback|FanUnknownCommanded fan, no feedback');
    await evaluate('[...document.querySelectorAll("#content .health-sections .card")][3].click()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .health-row")].map(r=>r.textContent).join("|")'), 'StorageOKNo problem reported|RecorderOK0 records lost|Event logOK0 records lost to the logs|Fault record storeReady|Temperature traceEvery 30 s|Health snapshotsEvery 60 s');
    await evaluate('chooseDevice(\'log\')');
    // Stale: paged card tabs mark it in the footer, so the cards and the pager still fit.
    assert.strictEqual(await evaluate('(()=>{demoFixtures.device=\'stale\';const ok=[\'maintenance\',\'history\'].every(t=>{deviceTab=t;render();const c=document.getElementById(\'content\');return c.scrollHeight<=c.clientHeight&&/Last known/.test(c.querySelector(\'.device-footer\').textContent)});deviceTab=\'info\';render();const info=!/Stale|Controller link/.test(document.getElementById(\'content\').textContent);deviceTab=\'overview\';render();const banner=/Last known snapshot/.test(document.getElementById(\'content\').textContent);demoFixtures.device=\'current\';deviceTab=\'log\';render();return ok&&info&&banner})()'), true);
    // Device cards: Overview six cards; Maintenance lists every task worst first, six per page; Info five cards (no Controller link).
    assert.strictEqual(await evaluate('(()=>{chooseDevice(\'overview\');const o=document.querySelectorAll(\'#content .card\').length;chooseDevice(\'maintenance\');const cards=[...document.querySelectorAll(\'#content button.card\')];const first=cards[0].classList.contains(\'card-due\');const count=document.querySelector(\'.device-footer span\').textContent;cards[0].click();const dialog=document.getElementById(\'message\').open;document.getElementById(\'message\').close();chooseDevice(\'info\');const i=document.querySelectorAll(\'#content button.card\').length;return [o,cards.length,first,count,dialog,i].join(\'|\')})()'), '6|6|true|8 items|true|5');
    // Settings cards: one Display page (no More); the brightness gauge (no number), dim choice (Off by default), Discard.
    assert.strictEqual(await evaluate('(()=>{switchMain(\'settings\');tab=\'display\';render();const more=[...document.querySelectorAll(\'#content button\')].some(b=>/More/.test(b.textContent))||/%/.test(document.querySelector(\'.gauge-card\').textContent)||candidate.dim!==0;document.querySelectorAll(\'.gauge-steps button\')[2].click();const b30=candidate.brightness;document.querySelector(\'.gauge button[aria-label="Increase brightness"]\').click();const b40=candidate.brightness;[...document.querySelectorAll(\'#content button.card\')].find(c=>/Dim when idle/.test(c.textContent)).click();const choices=[...document.querySelectorAll(\'#message-body .choice-grid button\')].map(b=>b.textContent).join(\',\');[...document.querySelectorAll(\'#message-body .choice-grid button\')].find(b=>b.textContent===\'5 min\').click();const dim=candidate.dim+\'|\'+/5 min/.test(document.getElementById(\'content\').textContent);[...document.querySelectorAll(\'#content button\')].find(b=>b.textContent===\'Discard\').click();return [more,b30,b40,choices,dim,candidate.brightness,candidate.dim].join(\'|\')})()'), 'false|30|40|Off,1 min,2 min,5 min,10 min,30 min|5|true|80|0');
    // Settings rail: Connections only when the controller enables it; System (power icon) holds reset/delete/restart; no Clock source.
    assert.strictEqual(await evaluate('(()=>{const rail=()=>[...document.querySelectorAll(\'.rail button\')].map(b=>b.textContent).join(\',\');const off=rail();const power=!!document.querySelector(\'.rail use[href="#i-power"]\');tab=\'time\';render();const clock=/Clock source/.test(document.getElementById(\'content\').textContent);demoFixtures.connection=\'enabled\';render();const on=rail();[...document.querySelectorAll(\'.rail button\')].find(b=>b.textContent===\'Connections\').click();const page=tab+\':\'+/Server/.test(document.getElementById(\'content\').textContent);demoFixtures.connection=\'disabled\';render();const fallback=tab;return [off,power,clock,on,page,fallback].join(\'|\')})()'), 'Display & interaction,Date & time,System,Programs,Recording|true|false|Display & interaction,Date & time,Connections,System,Programs,Recording|connections:true|display');
    // Settings > Recording (WI-H13, as the LVGL screens): the simulated controller's adjustable trace (1 s to 10 min) and
    // engineering-only health snapshots, the event log always on; on/off and the interval keypad change the trace together.
    await evaluate('switchMain("settings");tab="recording";render()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .card-value")].map(e => e.textContent).join("|")'), 'Every 30 s|On|Every 1 min|On|Always on');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .card")].map(c => c.tagName + (c.querySelector(".card-tag") ? "+set" : "")).join("|")'), 'BUTTON+set|BUTTON|DIV|DIV|DIV');
    assert.strictEqual(await evaluate('document.querySelector("#content .card.span-2 .card-caption").textContent + "|" + document.querySelectorAll("#content .card-caption")[2].textContent'), 'Allowed: 1 s to 10 min.|Set by engineering; shown only.');
    assert.strictEqual(await evaluate('document.getElementById("content").scrollHeight <= document.getElementById("content").clientHeight + 1'), true);
    // Furnace WI-J12-b: seven streams, two per page; the pager beside the event log; later pages fit too.
    assert.strictEqual(await evaluate('document.querySelector("#content .recording-pager .pager-label").textContent'), '1 / 4');
    await evaluate('recordingPage=1;render()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .card-label")].map(e => e.textContent).join("|") + "|" + (document.getElementById("content").scrollHeight <= document.getElementById("content").clientHeight + 1)'), 'Sensor temperaturesSet|Recording|Heater and fan outputsSet|Recording|Event log|true');
    await evaluate('recordingPage=3;render()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .card-value")].map(e => e.textContent).join("|")'), 'Every 1 min|Off|Always on');
    await evaluate('recordingPage=0;render()');
    await evaluate('document.querySelectorAll("#content button.card")[1].click()');
    assert.strictEqual(await evaluate('demoRecording[0].enabled + "|" + document.querySelectorAll("#content .card-value")[1].textContent + "|" + document.querySelector("#content .card.span-2 .card-caption").textContent'), 'false|Off|Applied by the controller.');
    await evaluate('document.querySelector("#content .card.span-2").click()');
    assert.strictEqual(await evaluate('!!touchKeyboard && touchKeyboard.options.min === 1 && touchKeyboard.options.max === 600'), true);
    await evaluate('document.getElementById("keyboard-input").value = "90"; applyKeyboard()');
    assert.strictEqual(await evaluate('demoRecording[0].interval + "|" + demoRecording[0].enabled + "|" + document.querySelector("#content .card.span-2 .card-value").textContent'), '90000|false|Every 1 min 30 s');
    assert.strictEqual(await evaluate('setRecording(demoRecording[0], true, 700000) + "|" + demoRecording[0].interval + "|" + setRecording(demoRecording[1], false, 60000)'), 'false|90000|false');
    await evaluate('resetDemoState()');
    assert.strictEqual(await evaluate('demoRecording[0].interval + "|" + demoRecording[0].enabled'), '30000|true');
    // Programs > Run history (WI-H13, as the LVGL labs): three simulated runs, newest first; a run opens with its facts and
    // its trace (setpoint, highest and lowest), or its stages; Back returns to the list, then to the library.
    await evaluate('switchMain("programs"); [...document.querySelectorAll(".program-toolbar button")].find(b => b.textContent === "Run history").click()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .log-text")].map(e => e.textContent).join("|")'), 'Epoxy system 1 · Completed · 4 h 00 min|Manual session · Stopped by the operator · 4 h 00 min|Epoxy system 2 · Interrupted by a restart; not resumed · 4 h 00 min');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .log-row")].map(r => r.dataset.tone).join("|")'), 'ok|due|fault');
    await evaluate('document.querySelectorAll("#content .log-row")[0].click()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .run-fact")].map(e => e.textContent).join("|")'), '29 Nov 2026 14:00|Completed|4 h 00 min|3 h 50 min|10 min|25.0 °C|Closed');
    assert.strictEqual(await evaluate('document.querySelectorAll("#content .run-chart polyline").length + "|" + document.querySelector("#content .run-trace small").textContent'), '3|Temperature, °C · one point every 6 min');
    await evaluate('[...document.querySelectorAll(".program-toolbar button")].find(b => b.textContent === "Stages").click()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .log-row")].map(r => r.textContent).join("|")'), '1 · Heating to 40.0 °CCompleted · 1 h 00 min · largest deviation 0.8 °C|2 · Hold at 40.0 °CCompleted · 1 h 00 min · largest deviation 1.1 °C|3 · Heating to 60.0 °CCompleted · 1 h 00 min · largest deviation 1.4 °C|4 · Hold at 60.0 °CCompleted · 1 h 00 min · largest deviation 1.7 °C');
    await evaluate('[...document.querySelectorAll(".program-toolbar button")].find(b => b.textContent === "Back").click()');
    assert.strictEqual(await evaluate('programRoute + "|" + document.querySelectorAll("#content .log-row").length'), 'runs|3');
    await evaluate('[...document.querySelectorAll(".program-toolbar button")].find(b => b.textContent === "Back").click()');
    assert.strictEqual(await evaluate('programRoute'), 'library');
    // Verifies: REQ-FUN-012. A historical program creates a separate draft, never a run.
    await evaluate('openRunRecord(0)');
    assert.strictEqual(await evaluate('!![...document.querySelectorAll("#content button")].find(b=>b.textContent==="Use as new program")'),true);
    await evaluate('[...document.querySelectorAll("#content button")].find(b=>b.textContent==="Use as new program").click()');
    assert.strictEqual(await evaluate('programEditor.id===null && JSON.stringify(programEditor.stages)===JSON.stringify(programCatalogue[0].stages)'),true);
    assert.strictEqual(await evaluate('programEditor.stages[0].target=45;cancelProgramEditor();programCatalogue[0].stages[0].target===40 && !demoRun'),true);
    await evaluate('openRunRecord(0);programCatalogue[0].revision++;[...document.querySelectorAll("#content button")].find(b=>b.textContent==="Use as new program").click()');
    assert.strictEqual(await evaluate('!programEditor && document.querySelector("#content").innerText.includes("This program version is unavailable.")'),true);
    await evaluate('programCatalogue[0].revision--;openRunRecord(0);[...document.querySelectorAll("#content button")].find(b=>b.textContent==="Use as new program").click();programEditor.name="Copied cure";programEditor.stages[1].minutes=110;render();saveProgramEditor()');
    await waitFor('!controller.pending && mainPage==="programs" && document.getElementById("message").open');
    assert.strictEqual(await evaluate('selectedProgram!==0 && programCatalogue[selectedProgram].name==="Copied cure" && programCatalogue[selectedProgram].stages[1].minutes===110 && programCatalogue[0].stages[1].minutes===120 && !demoRun'),true);
    await evaluate('document.getElementById("message").close();removeProgram(selectedProgram);selectedProgram=0');
    for(const index of [1,2]){
      await evaluate('openRunRecord('+index+')');
      assert.strictEqual(await evaluate('document.querySelector("#content .run-trace small").textContent'),
        index===1?'Manual sessions have no saved program.':'This program version is unavailable.');
      assert.strictEqual(await evaluate('document.querySelector("#content").innerText.includes("Use as new program")'),false);
    }
    await evaluate('programRoute="library";render()');
    // Settings > Programs (M21-7d, as the LVGL screens): the planning reference (5.0-40.0 C in 0.1 C steps) is changed through
    // its keypad while no program or Manual session runs; the controller refuses a value outside its range and keeps the value
    // in effect. The allowed range and the measured start are information. Ramps start from the reference (23 C, whole degrees).
    await evaluate('switchMain("settings");tab="programs";render()');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .card-value")].map(e => e.textContent).join("|")'), '23.0 °C|5.0–40.0 °C|Measured');
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .card")].map(c => c.tagName + (c.querySelector(".card-tag") ? "+set" : "")).join("|")'), 'BUTTON+set|DIV|DIV');
    assert.strictEqual(await evaluate('document.getElementById("content").scrollHeight <= document.getElementById("content").clientHeight + 1'), true);
    assert.strictEqual(await evaluate('(() => { const rail = document.querySelector(".rail"), screen = document.querySelector(".screen"); return rail.scrollHeight <= rail.clientHeight + 1 && rail.getBoundingClientRect().bottom <= screen.getBoundingClientRect().bottom + 1; })()'), true);
    assert.strictEqual(await evaluate('plannedAt(programCatalogue[0], 0) + "|" + planningStartC()'), '23|23');
    // The keypad applies 25.0; 45.0 is refused by the keypad, which stays open and leaves the value in effect.
    await evaluate('document.querySelector("#content .card.span-2").click()');
    assert.strictEqual(await evaluate('!!touchKeyboard && touchKeyboard.kind === "number" && touchKeyboard.options.min === 5 && touchKeyboard.options.max === 40'), true);
    await evaluate('document.getElementById("keyboard-input").value = "25.0"; applyKeyboard()');
    assert.strictEqual(await evaluate('controllerLimits().planningReference.value + "|" + document.querySelector("#content .card.span-2 .card-value").textContent + "|" + document.querySelector("#content .card.span-2 .card-caption").textContent'), '250|25.0 °C|Applied by the controller.');
    await evaluate('document.querySelector("#content .card.span-2").click(); document.getElementById("keyboard-input").value = "45.0"; applyKeyboard()');
    assert.strictEqual(await evaluate('(!!touchKeyboard) + "|" + controllerLimits().planningReference.value'), 'true|250');
    await evaluate('closeTouchKeyboard(false)');
    // The controller itself refuses 45.0 (outside its range) and keeps 25.0.
    assert.strictEqual(await evaluate('setPlanningReference(450) + "|" + controllerLimits().planningReference.value + "|" + document.querySelector("#content .card.span-2 .card-caption").textContent'), 'false|250|Refused: outside the allowed range.');
    // During a program run the reference is not offered: no Set tag, a plain card, the run caption, and no change.
    await evaluate('beginDemoRun(0, 60); mainPage = "settings"; tab = "programs"; render()');
    assert.strictEqual(await evaluate('(() => { const ref = document.querySelector("#content .card"); return [ref.tagName, !ref.querySelector(".card-tag"), ref.querySelector(".card-caption").textContent, setPlanningReference(230), controllerLimits().planningReference.value].join("|"); })()'), 'DIV|true|Can be changed when no program or Manual session runs.|false|250');
    // "Restart furnace" (WI-H09, as the LVGL screens): said at once to be unavailable during a run and the final cooling.
    assert.strictEqual(await evaluate('(() => { const m = document.getElementById("message"), say = () => document.getElementById("message-text").textContent; assessRestart(); const run = say(); m.close(); const phase = controller.phase; controller.phase = "cooling"; assessRestart(); const cooling = say(); m.close(); controller.phase = phase; return [phase, /while a program or Manual session runs/.test(run), /final cooling runs/.test(cooling)].join("|"); })()'), 'curing|true|true');
    await evaluate('resetDemoState(); setPlanningReference(230)');
    assert.strictEqual(await evaluate('controllerLimits().planningReference.value + "|" + planningStartC()'), '230|23');
    // Program rules (M21-7d, the controller's, with the planning reference): a Heating target that does not rise, a target over
    // 180 C and curing over 48 h are refused with the controller's texts, in the stage dialog and the program editor alike; a Hold
    // needs a Heating stage first; the editor refuses more than 18 stages. Manual's values stay inside the controller's limits.
    await evaluate('mainPage = "programs"; programRoute = "library"; render(); openProgramEditor(-1); programEditor.name = "Rule check"');
    // The controller answers each draft; the editors show its first error. The helpers draw a draft and wait for its answer.
    const editorRule = async stages => {
      await evaluate('programEditor.stages = ' + JSON.stringify(stages) + '; render()');
      await waitFor('programCheck.answer !== null', 40);
      return evaluate('programEditorErrors()[0] || null');
    };
    const dialogRule = async (stages, index) => {
      await evaluate('programEditor.stages = ' + JSON.stringify(stages) + '; openStageEditor(' + index + ')');
      await waitFor('programCheck.answer !== null', 40);
      const text = await evaluate('stageErrors()[0] || null');
      await evaluate('closeStageEditor()');
      return text;
    };
    const heat = (target, rate = 10) => ({kind: 'Heating', target, rateTenths: rate, minutes: 1});
    const hold = minutes => ({kind: 'Hold', target: 0, rateTenths: 0, minutes});
    const text = (key, ...args) => evaluate('t(' + [JSON.stringify(key), ...args].join(',') + ')');
    let two = [heat(60), heat(50)];
    assert.strictEqual(await dialogRule(two, 1), await text('UI_LAB_STAGE_ERROR_START_FORMAT', 2));
    assert.strictEqual(await editorRule(two), await text('UI_LAB_STAGE_ERROR_START_FORMAT', 2));
    const dialogTarget = await dialogRule([heat(190)], 0);
    assert.strictEqual(dialogTarget, await text('UI_LAB_STAGE_ERROR_TARGET_FORMAT', 1, 20, 180));
    assert.match(dialogTarget, /20–180/);
    assert.strictEqual(await editorRule([heat(190)]), await text('UI_LAB_PROGRAM_ERROR_TARGET_FORMAT', 1, 20, 180));
    const total = await editorRule([heat(40), hold(2880)]);
    assert.strictEqual(total, await text('UI_LAB_STAGE_ERROR_TOTAL_FORMAT', 48, 0));
    assert.match(total, /48 h 00 min/);
    // A Hold beyond the longest curing is a Hold error, as the controller reports it (review).
    assert.strictEqual(await editorRule([heat(40), hold(2881)]), await text('UI_LAB_STAGE_ERROR_HOLD_LONG_FORMAT', 2, 48, 0));
    assert.strictEqual(await editorRule([heat(40), hold(2863)]), null);
    assert.strictEqual(await editorRule([hold(5)]), await text('UI_LAB_STAGE_ERROR_HOLD_FIRST_FORMAT', 1));
    assert.strictEqual(await editorRule(Array.from({length: 19}, (_, i) => heat(30 + i))), await text('UI_LAB_PROGRAM_ERROR_STAGES', 18));
    assert.strictEqual(await evaluate('(() => { setManualValue("target", 190); const high = manualDraft.target; setManualValue("target", 5); const low = manualDraft.target; setManualValue("rate", 9); const fast = manualDraft.rate; setManualValue("rate", 0); const slow = manualDraft.rate; manualDraft = {target: 121, rate: 1.9}; return [high, low, fast, slow].join("|"); })()'), '180|20|3|0.1');
    await evaluate('cancelProgramEditor()');
    assert.strictEqual(await evaluate('mainPage + "|" + programEditor'), 'programs|null');
    // WI-A06 slice 3 (owner 2026-12-03): a stored program's Heating durations and graph come from the controller's check when
    // it opens, "Checking with the controller…" until the answer; the minutes stored with the demo program are never shown.
    await evaluate('mainPage="programs";programRoute="detail";selectedProgram=0;render()');
    assert.strictEqual(await evaluate('document.querySelector("#content .program-checking")?.textContent'), 'Checking with the controller…');
    await sleep(300);
    assert.strictEqual(await evaluate('!!document.querySelector("#content .program-checking")+"|"+!!document.querySelector("#content .program-graph")'), 'false|true');
    await evaluate('programRoute="stages";programStagePage=0;render()');
    const storedTimes = await evaluate('programCatalogue[0].stages.slice(0,9).map(s=>minutesText(s.minutes)).join("|")');
    const plannedTimes = await evaluate(`(()=>{const p=programCatalogue[0],a=programCheck.answer;return p.stages.slice(0,9).map((s,i)=>s.kind==='Hold'?minutesText(s.minutes):minutesText(Math.ceil((a.plan[i].endS-(i?a.plan[i-1].endS:0))/60))).join('|');})()`);
    assert.notStrictEqual(plannedTimes, storedTimes);
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#content .stage-time")].map(e=>e.textContent).join("|")'), plannedTimes);
    await evaluate('programRoute="library";render()');

    // WI-A06 slice 2 (owner 2026-12-02): the editors show the controller's answer to the draft; they compute no program
    // rules or Heating durations themselves.
    assert.strictEqual(await evaluate('[typeof curingEstimateSeconds, typeof stageRuleProblem, typeof stageRuleText, typeof reflowStages, typeof stageStarts].join("|")'),
                       'undefined|undefined|undefined|undefined|undefined');
    // The program editor says the curing estimate the controller answered for the plan, after its answer.
    await evaluate('mainPage="programs";programRoute="detail";selectedProgram=0;render();openProgramEditor(0)');
    assert.strictEqual(await evaluate('document.querySelector(".edit-note").textContent'), 'Checking with the controller…');
    assert.strictEqual(await evaluate('[...document.querySelectorAll(".program-editor-actions button")].find(b=>b.textContent==="Save program").disabled'), false);
    await sleep(300);
    const estimateNote = await evaluate(`(()=>{const d={name:programEditor.name,fillStage:255,fillMinutes:0,stages:programEditor.stages.map(s=>s.kind==='Hold'?{kind:2,target:0,rate:0,minutes:s.minutes}:{kind:1,target:s.target*10,rate:s.rateTenths,minutes:0})};
      const m=Math.ceil(answerProgramCheck(d).curingEstimateS/60);return t('UI_LAB_PROGRAM_ESTIMATE_FORMAT',t('UI_LAB_HOURS_MINUTES_LONG_FORMAT',Math.floor(m/60),m%60));})()`);
    assert.match(estimateNote, /^Curing estimate: \d+ h \d\d min[^.]*\.$/);
    assert.strictEqual(await evaluate('document.querySelector(".edit-note").textContent'), estimateNote);
    // A blank name is the editor's own error.
    await evaluate('programEditor.name="";render()');
    assert.strictEqual(await evaluate('document.querySelector(".edit-note").textContent+"|"+document.querySelector(".edit-note").classList.contains("error")'), 'Enter a program name.|true');
    await evaluate('cancelProgramEditor()');
    // The stage dialog: Heating 120 C at 1.0 C/min from the planning reference 23.0 C is 97 min (the controller's plan,
    // pending until it answers); typing 60 min asks for the nearest rate, 1.6 C/min (61 min), and says so.
    await evaluate('openProgramEditor(-1);programEditor.name="Fill check";programEditor.stages=[{kind:"Heating",target:120,rateTenths:10,minutes:NaN}];openStageEditor(0)');
    assert.strictEqual(await evaluate('document.getElementById("stage-minutes").value'), '…');
    await waitFor('document.getElementById("stage-minutes").value === "97"', 30);
    // Verifies: REQ-FUN-017, TEST-010. Final cooling is automatic.
    assert.deepStrictEqual(await evaluate('[...document.querySelectorAll("#stage-dialog .stage-types button")].map(b=>b.textContent.trim())'),
      ['Heating', 'Hold']);
    assert.strictEqual(await evaluate('document.querySelector("#stage-dialog .edit-note").textContent'), 'Curing estimate: 1 h 37 min.');
    await evaluate('changeStage("minutes",60)');
    assert.strictEqual(await evaluate('document.querySelector("#stage-dialog .edit-note").textContent'), 'Checking with the controller…');
    await waitFor('document.getElementById("stage-rateTenths").value === "1.6" && document.getElementById("stage-minutes").value === "61"', 40);
    const nearestNote = 'No rate gives exactly 60 min: 1.6 °C/min gives 61 min.';
    await waitFor('document.querySelector("#stage-dialog .edit-note").textContent === ' + JSON.stringify(nearestNote), 40);
    assert.strictEqual(await evaluate('document.querySelector(".edit-actions .primary").disabled+"|"+currentStage().rateTenths+"|"+currentStage().minutes'), 'false|16|61');
    // An answer for an older number changes nothing that is shown.
    await evaluate('receiveProgramCheck(answerProgramCheck({name:"",fillStage:255,fillMinutes:0,stages:[]},undefined,undefined,programCheck.number-1))');
    await sleep(200);
    assert.strictEqual(await evaluate('document.querySelector("#stage-dialog .edit-note").textContent+"|"+document.getElementById("stage-minutes").value'), nearestNote + '|61');
    // Changing the target clears the note and plans again: 100 C at 1.6 C/min from 23.0 C is 49 min.
    await evaluate('changeStage("target",100)');
    await waitFor('document.getElementById("stage-minutes").value === "49"', 40);
    assert.match(await evaluate('document.querySelector("#stage-dialog .edit-note").textContent'), /^Curing estimate: /);
    // The controller's errors are shown from its answer; Save is refused only for them.
    await evaluate('changeStage("target",190)');
    await waitFor('document.querySelector("#stage-dialog .edit-note").classList.contains("error")', 40);
    assert.strictEqual(await evaluate('document.querySelector("#stage-dialog .edit-note").textContent+"|"+document.querySelector(".edit-actions .primary").disabled'), 'Stage 1: target must be 20–180 °C.|true');
    await evaluate('closeStageEditor();cancelProgramEditor()');
    await evaluate('switchMain("settings")');
    // Set date & time: 31 Jan -> Feb clamps the day; Cancel changes nothing; Set moves the clock; 12-hour adds AM/PM.
    assert.strictEqual(await evaluate('(()=>{tab=\'time\';render();const before=clockOffsetMs;document.querySelector(\'.clock-card\').click();const cols=()=>[...document.querySelectorAll(\'#message-body .clock-column\')];const value=n=>cols()[n].querySelector(\'strong\').textContent;const step=(n,dir)=>cols()[n].querySelectorAll(\'button\')[dir>0?0:1].click();while(value(1)!==\'Jan\')step(1,1);while(value(0)!==\'31\')step(0,1);step(1,1);const clamped=(value(0)===String(daysInMonth(+value(2),2)))+\' \'+value(1);[...document.querySelectorAll(\'#message-actions button\')].find(b=>b.textContent===\'Cancel\').click();const unchanged=clockOffsetMs===before;document.querySelector(\'.clock-card\').click();step(2,1);[...document.querySelectorAll(\'#message-actions button\')].find(b=>b.textContent===\'Set date & time\').click();const moved=clockNow().getFullYear()===new Date().getFullYear()+1&&document.getElementById(\'message-title\').textContent===\'Date and time set\';document.getElementById(\'message\').close();clockOffsetMs=0;candidate.format=\'12-hour\';render();document.querySelector(\'.clock-card\').click();const twelve=cols().length===6&&/^(AM|PM)$/.test(value(5));document.getElementById(\'message\').close();candidate.format=\'24-hour\';render();return [clamped,unchanged,moved,twelve].join(\'|\')})()'), 'true Feb|true|true|true');
    await sleep(50);
    assert.strictEqual(await evaluate('document.getElementById(\'message-body\').children.length+\'|\'+dirty()'), '0|false');
    // The controller's clock is universal time, shown as UTC whatever the browser's zone (M21-7e).
    assert.strictEqual(await evaluate('(()=>{clockOffsetMs=0;tab="time";render();return document.querySelector(".clock-card").textContent.includes("· UTC")})()'), true);
    // Read through UTC getters whatever the host's zone, also across a European summer-time change (2027-03-28 01:30Z).
    assert.strictEqual(await evaluate('(()=>{const c=utcClock(Date.UTC(2027,2,28,1,30));return [c.getFullYear(),c.getMonth(),c.getDate(),c.getHours(),c.getMinutes(),c.getDay()].join(",")})()'), '2027,2,28,1,30,0');
    await evaluate('mainPage=\'device\';deviceTab=\'log\';render()');

    for (const [width, height] of [[800, 480], [800, 640], [1024, 600]]) {
      await call('Emulation.setDeviceMetricsOverride', {
        width: width + 48, height: height + 200, deviceScaleFactor: 1, mobile: false
      });
      await evaluate('document.querySelector(\'#demo-size [data-value="' + width + 'x' + height + '"]\').click()');
      assert.deepStrictEqual(await evaluate('(()=>{const s=document.querySelector(\'.screen\');return [s.offsetWidth,s.offsetHeight]})()'), [width, height]);
    }

    await evaluate('document.querySelector(\'#demo-scale [data-value="inspect"]\').click()');
    assert.deepStrictEqual(await evaluate('(()=>{const s=document.querySelector(\'.screen\'),r=s.getBoundingClientRect();return [s.offsetWidth,s.offsetHeight,Math.round(r.width),Math.round(r.height),document.getElementById(\'viewport-area\').classList.contains(\'inspect-mode\')]})()'), [1024, 600, 1024, 600, true]);
    await evaluate('document.querySelector(\'#demo-scale [data-value="fit"]\').click()');
    await evaluate('document.querySelector(\'#demo-size [data-value="800x480"]\').click()');
    await evaluate('tell(\'P1 dialog\',\'Dialog fixture\')');
    // An information dialog (tell) closes with Close, never Cancel (M21-7d; the choice and confirm dialogs keep Cancel).
    assert.strictEqual(await evaluate('[...document.querySelectorAll("#message-actions button")].map(b => b.textContent).join("|")'), 'Close');
    assert.strictEqual(await evaluate('document.getElementById(\'message\').open'), true);
    assert.strictEqual(await evaluate('(()=>{const r=document.getElementById(\'message\').getBoundingClientRect();return r.left>=0&&r.top>=0&&r.right<=innerWidth+1&&r.bottom<=innerHeight+1})()'), true);
    await evaluate('document.getElementById(\'message\').close()');

    // Scenarios: each fast-forwards to its event through the HMI's own fault and link paths.
    await evaluate('playScenario(\'overtemperature\')');
    await waitFor('demoRun && demoRun.phase === \'fault\'', 90);
    assert.strictEqual(await evaluate('(()=>{const d=document.getElementById(\'message\');return d.open&&d.classList.contains(\'alert-fault\')&&document.getElementById(\'message-title\').textContent})()'), 'Over-temperature');
    assert.strictEqual(await evaluate('(()=>{const b=[...document.querySelectorAll(\'#content button\')].map(x=>x.textContent);return b.includes(\'Stop\')&&!b.includes(\'Pause\')&&!b.includes(\'Return Home\')&&document.querySelector(\'.run-title .run-fault\').textContent===\'Over-temperature\'&&demoMeasured(demoRun.program,demoRun.elapsed)>180})()'), true);
    await evaluate('document.querySelector(\'#message-actions button\').click()');
    await sleep(100);
    assert.strictEqual(await evaluate('document.getElementById(\'message\').classList.contains(\'alert-dialog\')'), false);
    assert.match(await evaluate('notifications().map(n => n.title).join(\'|\')'), /Over-temperature/);
    // A faulted run stays until the operator stops it (owner 2026-11-11, Phase 21 M21-5b).
    await evaluate('[...document.querySelectorAll(\'#content button\')].find(button => button.textContent === \'Stop\').click()');
    assert.strictEqual(await evaluate('mainPage + \'|\' + (demoRun === null)'), 'home|true');
    // The fault is the controller's entry: the Faults dialog acknowledges it, and Home keeps it latched
    // after the run until it is recovered (Phase 21 M21-5c).
    assert.strictEqual(await evaluate('mainPage+"|"+demoFaults.length+"|"+demoFaults[0].id+"|"+demoFaults[0].active'), 'home|1|16|false');
    await evaluate('document.querySelector(".fault-banner").click()');
    assert.strictEqual(await evaluate('document.getElementById("message").open&&document.getElementById("message-title").textContent'), 'Controller faults');
    await evaluate('[...document.querySelectorAll("#message-actions button, .fault-row button")].find(b=>b.textContent==="Acknowledge").click()');
    assert.strictEqual(await evaluate('demoFaults[0].acknowledged'), true);
    await evaluate('[...document.querySelectorAll(".fault-row button")].find(b=>b.textContent==="Recover").click()');
    assert.strictEqual(await evaluate('demoFaults.length+"|"+!!document.querySelector(".fault-banner")'), '0|false');
    await evaluate('document.getElementById("message").close()');
    // WI-A06 (SIMULATION ONLY): the simulated PROGRAM_CHECK answers as the controller, with the firmware's own cases
    // (core/program test_editing.c, fixture profile A), as tests/host/simulated_program_check_tests.c for the labs.
    await evaluate(`window.__A=${JSON.stringify({maxStages: 18, targetMin: 200, targetMax: 1800, rateMin: 1, rateMax: 30, curingMaxMinutes: 2880, recommendedMinutes: 0})};
      window.__ref=()=>({name:'Reference',fillStage:255,fillMinutes:0,stages:[{kind:1,target:800,rate:20,minutes:0},{kind:2,target:0,rate:0,minutes:30},{kind:1,target:1500,rate:10,minutes:0},{kind:2,target:0,rate:0,minutes:60}]});
      window.__check=(d,ref=200,l=window.__A)=>answerProgramCheck(d,l,ref,7);
      window.__fill=(ref,stage,minutes,l=window.__A)=>{const d=window.__ref();d.fillStage=stage;d.fillMinutes=minutes;const a=answerProgramCheck(d,l,ref,7);return [a.fillResult,a.fillFrom,a.fillOptions.map(o=>o.rate+':'+o.stageS).join(',')].join('|');}`);
    assert.strictEqual(await evaluate('(()=>{const a=__check(__ref());return [a.number,a.valid,a.errorStage,a.curingEstimateS,a.plan.map(p=>p.endS+"@"+p.endTenths).join(","),a.exceedsRecommended,a.aboveMaximum,a.fillResult].join("|")})()'),
        '7|true|255|11400|1800@800,3600@800,7800@1500,11400@1500|false|false|0');
    assert.strictEqual(await evaluate('(()=>{const d={name:"Round",fillStage:255,fillMinutes:0,stages:[{kind:1,target:201,rate:7,minutes:0},{kind:1,target:202,rate:3,minutes:0}]};return __check(d).plan.map(p=>p.endS).join(",")})()'), '9,29');
    assert.strictEqual(await evaluate('__check(__ref(),950).plan.map(p=>p.endS).join(",")'), '0,1800,6000,9600');
    assert.strictEqual(await evaluate('(()=>{const d=__ref();d.stages[2].target=1900;const a=__check(d);return [a.valid,a.errorReason,a.errorField,a.errorStage,a.plan.length,a.plan[2].endS,a.exceedsRecommended].join("|")})()'), 'false|13|6|2|4|10200|false');
    assert.strictEqual(await evaluate('(()=>{const d=__ref();d.stages[2].rate=0;const a=__check(d);return [a.errorReason,a.errorField,a.errorStage,a.plan.length,a.curingEstimateS].join("|")})()'), '12|7|2|0|0');
    assert.strictEqual(await evaluate('(()=>{const d=__ref();d.stages[2].target=800;const a=__check(d);return [a.errorReason,a.errorField,a.errorStage].join("|")})()'), '11|6|2');
    assert.strictEqual(await evaluate('(()=>{const d=__ref();d.stages[1].minutes=0;const a=__check(d);return [a.errorReason,a.errorField,a.errorStage].join("|")})()'), '12|8|1');
    assert.strictEqual(await evaluate('(()=>{const d=__ref();d.stages=[{kind:2,target:0,rate:0,minutes:10}];const a=__check(d);return [a.errorReason,a.errorField,a.errorStage,a.plan.length].join("|")})()'), '10|5|0|0');
    assert.strictEqual(await evaluate('(()=>{const r=[];for(const n of ["", " \\u00a0 ", "0123456789012345678901234567890", "01234567890123456789012345678901", "A\\tB", "Програма"]){const d=__ref();d.name=n;const a=__check(d);r.push(a.valid?"ok":a.errorReason+"/"+a.errorField)}return r.join(",")})()'), 'ok,4/3,ok,15/3,6/3,ok');
    assert.strictEqual(await evaluate('(()=>{const l={...__A,recommendedMinutes:189};const a=__check(__ref(),200,l);const m={...__A,curingMaxMinutes:189};const b=__check(__ref(),200,m);return [a.valid,a.exceedsRecommended,a.aboveMaximum,b.valid,b.errorReason,b.errorField,b.aboveMaximum,b.exceedsRecommended,b.curingEstimateS].join("|")})()'), 'true|true|false|false|13|9|true|true|11400');
    assert.strictEqual(await evaluate('__fill(200,0,30)'), '1|200|20:1800');
    assert.strictEqual(await evaluate('__fill(200,0,250)'), '2|200|3:12000,2:18000');
    assert.strictEqual(await evaluate('__fill(200,2,35)'), '1|800|20:2100');
    assert.strictEqual(await evaluate('__fill(200,2,23)'), '2|800|30:1400');
    assert.strictEqual(await evaluate('__fill(200,2,10000)'), '2|800|1:42000');
    assert.strictEqual(await evaluate('__fill(200,0,19)'), '5|200|');
    assert.strictEqual(await evaluate('__fill(200,0,130,{...__A,rateMin:5})'), '2|200|5:7200');
    assert.strictEqual(await evaluate('[__fill(200,1,30),__fill(200,4,30),__fill(800,0,30),__fill(200,0,0)].join(" ")'), '3|0| 3|0| 4|800| 6|200|');
    // The simulated link answers each check with its number, after a short delay.
    await evaluate('window.__answers=[];requestProgramCheck(__ref(),a=>__answers.push(a.number));requestProgramCheck(__ref(),a=>__answers.push(a.number))');
    await waitFor('window.__answers.length === 2', 30);
    assert.strictEqual(await evaluate('__answers[1]===programCheckAsked&&__answers[0]===programCheckAsked-1'), true);
    // WI-F08: a latch only a service action recovers says so and offers no Recover, as on the screens.
    await evaluate("demoFaults.push({id:15,source:0,active:false,latched:true,acknowledged:true,recovery:'service',occurrences:1});openFaults()");
    assert.strictEqual(await evaluate('[...document.querySelectorAll(".fault-row small")].some(s=>s.textContent===t("UI_LAB_FAULT_SERVICE_NEEDED"))+"|"+[...document.querySelectorAll(".fault-row button")].some(b=>b.textContent==="Recover")'), 'true|false');
    await evaluate('demoFaults=[];document.getElementById("message").close();render()');
    // A quality decision: a panel that cannot be dismissed, with the time left; Continue ends it.
    await evaluate('playScenario(\'decision\')');
    await waitFor('demoDecision !== null', 90);
    assert.strictEqual(await evaluate('document.getElementById("message").open&&document.getElementById("message-title").textContent'), 'Decision needed: Temperature lagging behind');
    assert.match(await evaluate('document.querySelector(".decision-time").textContent'), /^Time left: [0-9]+:[0-9]{2}$/);
    assert.strictEqual(await evaluate('(()=>{const b=[...document.querySelectorAll("#content button")].map(x=>x.textContent);return !b.includes("Pause")&&!b.includes("Resume")})()'), true);
    await evaluate('[...document.querySelectorAll("#message-actions button")].find(b=>b.textContent==="Continue").click()');
    assert.strictEqual(await evaluate('demoDecision===null&&!document.getElementById("message").open'), true);

    // WI-E15 (wire 0.17, owner 2026-11-30): a run paused by a lost measurement counts its assistance time down.
    await evaluate('playScenario(\'measurement-lost\')');
    await waitFor('!!demoRun && demoRun.assistance != null', 90);
    const lostText = /^Measurement lost — the run ends in [0-9]:[0-9]{2} unless the measurement returns$/;
    assert.match(await evaluate('document.querySelector(".pause-notice").textContent'), lostText);
    const lostFirst = await evaluate('document.querySelector(".pause-notice").textContent');
    await waitFor('document.querySelector(".pause-notice").textContent !== ' + JSON.stringify(lostFirst), 30);
    assert.match(await evaluate('document.querySelector(".pause-notice").textContent'), lostText);
    // Without the link the time is unknown, not live.
    assert.strictEqual(await evaluate('(()=>{demoLinkLost=true;const text=assistanceText();demoLinkLost=false;return text})()'),
                       'Measurement lost — the run ends in Unknown unless the measurement returns');
    await evaluate('stopScenario();[...document.querySelectorAll("#content button")].find(b=>b.textContent==="Resume").click()');
    assert.strictEqual(await evaluate('demoRun.assistance===null&&!document.querySelector(".pause-notice")'), true);
    await evaluate('resetDemoState();render()');
    // The same countdown on a Manual session (HMI #29 review: no lab reached it before).
    await evaluate('playScenario(\'manual-measurement-lost\')');
    await waitFor('!!demoRun && demoRun.assistance != null', 90);
    assert.strictEqual(await evaluate('mainPage+"|"+demoRun.mode+"|"+demoRun.paused'), 'manual-running|manual|true');
    const manualFirst = await evaluate('document.querySelector(".pause-notice").textContent');
    assert.match(manualFirst, lostText);
    await waitFor('document.querySelector(".pause-notice").textContent !== ' + JSON.stringify(manualFirst), 30);
    await evaluate('resetDemoState();render()');
    // WI-F03: a finished run says how many repeats a Continue covered, and the Faults dialog counts them per entry.
    await evaluate('playScenario(\'covered\')');
    await waitFor('!!demoRun && demoRun.phase === \'cooling\'', 120);
    assert.strictEqual(await evaluate('document.querySelector(".covered-notice").textContent'), 'Covered repeats: 3');
    // Device parity (HMI #29 review): a completed run in its final cooling offers Return Home, never Pause or Stop.
    assert.strictEqual(await evaluate('(()=>{const b=[...document.querySelectorAll(".run-controls>button")].map(x=>x.textContent);return b.includes("Return Home")&&!b.includes("Pause")&&!b.includes("Stop")})()'), true);
    await evaluate('stopScenario();[...document.querySelectorAll("#content button")].find(b=>b.textContent.startsWith("Faults")).click()');
    assert.deepStrictEqual(await evaluate('[...document.querySelectorAll(".fault-row small")].map(x=>x.textContent)'), [
      'Cleared, acknowledged', 'Continued for this run · 3 repeats covered, cover used up',
      'Cleared, latched, acknowledged', '2 repeats were covered']);
    await evaluate('document.getElementById("message").close()');
    // Return Home leaves the cooling running.
    await evaluate('[...document.querySelectorAll(".run-controls>button")].find(b=>b.textContent==="Return Home").click()');
    assert.strictEqual(await evaluate('mainPage+"|"+demoRun.phase'), 'home|cooling');
    await evaluate('resetDemoState();render()');

    await evaluate('playScenario(\'link-lost\')');
    await waitFor('demoLinkLost', 90);
    assert.strictEqual(await evaluate('(()=>{const values=[...document.querySelectorAll(\'.run-line .run-reading strong\')].map(x=>x.textContent),stop=[...document.querySelectorAll(\'#content button\')].find(x=>x.textContent===\'Stop\');return values.every(v=>v===\'-- stale\')&&stop.disabled&&document.getElementById(\'message-title\').textContent===\'Connection lost\'})()'), true);
    await waitFor('!demoLinkLost && !scenarioPlayer', 60);
    assert.strictEqual(await evaluate('document.getElementById(\'message-title\').textContent'), 'Connection restored');
    await evaluate('document.getElementById(\'message\').close()');

    await evaluate('playScenario(\'power-loss\')');
    await waitFor('!scenarioPlayer && document.getElementById(\'message\').open', 120);
    assert.strictEqual(await evaluate('mainPage + \'|\' + document.getElementById(\'message-title\').textContent + \'|\' + demoFault'), 'home|Power interrupted|power-loss');
    await evaluate('resetDemoState();render();updateExpoControls()');

    // Theme switch: setHmiTheme accepts only generated themes; a probe theme reaches every screen.
    assert.strictEqual(await evaluate("setHmiTheme('no-such-theme')+'|'+setHmiTheme(HMI_THEMES[0].id)+'|'+document.documentElement.dataset.hmiTheme"), 'false|true|' + await evaluate('HMI_THEMES[0].id'));
    const themeProbe = JSON.parse(await evaluate(THEME_PROBE));
    assert.deepStrictEqual(themeProbe.problems, [], 'colours not following the theme');
    assert(themeProbe.checked > 3000, 'theme probe checked only ' + themeProbe.checked + ' colours');
    // Language: setHmiLanguage accepts only catalogue languages; a pseudo language reaches every screen.
    assert.strictEqual(await evaluate("setHmiLanguage('xx')+'|'+setHmiLanguage(HMI_LANGUAGES[0].tag)+'|'+document.querySelector('.screen').lang"), 'false|true|' + await evaluate('HMI_LANGUAGES[0].tag'));
    assert.deepStrictEqual(JSON.parse(await evaluate(PSEUDO_PROBE)), [], 'text outside the string catalogue');
    assert.strictEqual(await evaluate(PRESENTATION_CHOICE), 'DIV,DIV|BUTTON,BUTTON|xx:true|probe|en|dark');

    await call('Emulation.setDeviceMetricsOverride', {
      width: 390, height: 800, deviceScaleFactor: 1, mobile: true
    });
    await sleep(200);
    const phone = await evaluate('(()=>{const s=document.querySelector(\'.screen\'),r=s.getBoundingClientRect();return {scroll:document.documentElement.scrollWidth,inner:innerWidth,width:Math.round(r.width),hint:getComputedStyle(document.getElementById(\'rotate-hint\')).display}})()');
    assert(phone.scroll <= phone.inner + 1);
    assert(phone.width <= phone.inner);
    assert.notStrictEqual(phone.hint, 'none');
    await evaluate('document.getElementById(\'fullscreen-toggle\').click()');
    await sleep(300);
    const fullscreen = await evaluate('({actual:!!document.fullscreenElement,fallback:document.querySelector(\'.demo-shell\').classList.contains(\'is-fallback-fullscreen\')})');
    assert(fullscreen.actual || fullscreen.fallback);
    // Fullscreen: the website bar goes and the control panel becomes a side menu behind a handle.
    assert.strictEqual(await evaluate('(()=>{const shell=document.getElementById(\'demo-shell\'),panel=document.getElementById(\'control-panel\');return shell.classList.contains(\'is-full\')&&getComputedStyle(document.querySelector(\'.site-bar\')).display===\'none\'&&getComputedStyle(panel).visibility===\'hidden\'&&getComputedStyle(document.getElementById(\'drawer-toggle\')).display!==\'none\'})()'), true);
    await evaluate('document.getElementById(\'drawer-toggle\').click()');
    await sleep(400);
    assert.strictEqual(await evaluate('getComputedStyle(document.getElementById(\'control-panel\')).visibility'), 'visible');
    await evaluate('document.getElementById(\'drawer-close\').click()');
    assert.strictEqual(await evaluate('document.getElementById(\'demo-shell\').classList.contains(\'drawer-open\')'), false);
    assert.strictEqual(exceptions.length, 0, JSON.stringify(exceptions));
    console.log('PASS: HTML demo viewport, control panel, playback, scenarios and controller alerts, keyboard, dialog, theme switch, pseudo language, mobile fit, fullscreen side menu and exception checks.');
}).then(cyrillicKeyboardCheck).catch(error => {
  console.error(error.stack || error);
  process.exitCode = 1;
});

// WI-H10: with the configuration on (the page opened with ?cyrillic-keyboard=1) the keyboard
// has a layout key; the Cyrillic (BDS) layout types and shows a Cyrillic name.
function cyrillicKeyboardCheck() {
  return withDemoPage({profile: 'p1-browser-profile-cyrillic', debugPort: 9245, query: '?cyrillic-keyboard=1'}, async ({evaluate, waitFor, exceptions}) => {
    assert.strictEqual(await evaluate('CYRILLIC_KEYBOARD'), true);
    await evaluate('skipDemoIntro()');
    await waitFor('!document.getElementById("demo-intro")');
    await evaluate('document.getElementById(\'try-text-keyboard\').click()');
    await waitFor('!document.getElementById(\'touch-keyboard\').hidden');
    const rows = 'Array.from(document.querySelectorAll(\'#touch-keyboard .keyboard-row\')).map(row => row.textContent)';
    assert.strictEqual(await evaluate('document.querySelectorAll(\'#touch-keyboard .layout-key\').length'), 1);
    assert.strictEqual(await evaluate('document.querySelector(\'#touch-keyboard .layout-key\').textContent'), 'АБВ');
    assert.strictEqual(await evaluate(rows + '[1]'), 'qwertyuiop');
    await evaluate('document.querySelector(\'#touch-keyboard .layout-key\').click()');
    assert.strictEqual(await evaluate('document.querySelector(\'#touch-keyboard .layout-key\').textContent'), 'ABC');
    assert.deepStrictEqual(await evaluate(rows + '.slice(0, 3)'),
        ['1234567890-', 'уеишщксдзц', 'ьяаожгтнвмч']);
    assert.strictEqual(await evaluate(rows + '[3].replace(/Caps|Delete/g, \'\')'), 'ѝюйъэфхпрлб');
    // Clear, then type "Българскиѝ Ѝ" (Caps before each capital; the space key is the one that is blank).
    await evaluate('Array.from(document.querySelectorAll(\'#touch-keyboard button\')).find(key => key.textContent === \'Clear\').click()');
    const typed = ['Б', 'ъ', 'л', 'г', 'а', 'р', 'с', 'к', 'и', 'ѝ', 'Ѝ'];
    for (const character of typed) {
        if (character === 'Б' || character === 'Ѝ') await evaluate('Array.from(document.querySelectorAll(\'#touch-keyboard button\')).find(key => key.textContent === \'Caps\').click()');
        await evaluate('Array.from(document.querySelectorAll(\'#touch-keyboard button\')).find(key => key.textContent === ' + JSON.stringify(character) + ').click()');
        await sleep(30);
    }
    const name = typed.join('');
    assert.strictEqual(await evaluate('document.getElementById(\'keyboard-input\').value'), name);
    assert.strictEqual(await evaluate('document.getElementById(\'keyboard-count\').textContent'), '11 / 31');
    // The page draws Cyrillic with its own face: Tomorrow HMI with the Tektur fallback.
    assert.strictEqual(await evaluate('document.fonts.load(\'500 16px "Tomorrow HMI"\', ' + JSON.stringify(name) + ').then(faces => faces.length > 0 && document.fonts.check(\'500 16px "Tomorrow HMI"\', ' + JSON.stringify(name) + '))'), true);
    // 31 characters fit and the 32nd does not.
    await evaluate('Array.from(document.querySelectorAll(\'#touch-keyboard button\')).find(key => key.textContent === \'Clear\').click()');
    for (let count = 0; count < 33; count += 1) await evaluate('Array.from(document.querySelectorAll(\'#touch-keyboard button\')).find(key => key.textContent === \'у\').click()');
    assert.strictEqual(await evaluate('Array.from(document.getElementById(\'keyboard-input\').value).length'), 31);
    assert.strictEqual(await evaluate('document.getElementById(\'keyboard-count\').textContent'), '31 / 31');
    // Back to Latin; Apply shows the name typed.
    await evaluate('document.querySelector(\'#touch-keyboard .layout-key\').click()');
    assert.strictEqual(await evaluate(rows + '[1]'), 'qwertyuiop');
    await evaluate('Array.from(document.querySelectorAll(\'#touch-keyboard button\')).find(key => key.textContent === \'Clear\').click()');
    await evaluate('document.querySelector(\'#touch-keyboard .layout-key\').click()');
    for (const character of typed.slice(0, 3)) {
        if (character === 'Б') await evaluate('Array.from(document.querySelectorAll(\'#touch-keyboard button\')).find(key => key.textContent === \'Caps\').click()');
        await evaluate('Array.from(document.querySelectorAll(\'#touch-keyboard button\')).find(key => key.textContent === ' + JSON.stringify(character) + ').click()');
    }
    await evaluate('document.getElementById(\'keyboard-apply\').click()');
    assert.strictEqual(await evaluate('document.getElementById(\'message-text\').textContent'), typed.slice(0, 3).join(''));
    assert.strictEqual(exceptions.length, 0, JSON.stringify(exceptions));
    console.log('PASS: HTML demo Cyrillic keyboard (layout key, BDS rows, typing, 31 characters, Latin return) with the configuration on');
  });
}
