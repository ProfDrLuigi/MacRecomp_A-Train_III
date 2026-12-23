'use strict';
const by=id=>document.getElementById(id);
const kind=document.body.dataset.guide==="editor"?"editor":"game";
const names=Object.keys(guides);
let lang=location.hash.slice(1).toUpperCase();
if(!Object.prototype.hasOwnProperty.call(guides,lang))lang="EN";
let state={lang,topic:-1,term:"",scroll:0},past=[],future=[];
const main=by("body"),input=by("query"),language=by("language");
const fold=s=>s.normalize("NFD").replace(/\p{M}/gu,"").toLowerCase();
function node(tag,text,className){
    const e=document.createElement(tag);
    if(text!==undefined)e.textContent=text;
    if(className)e.className=className;
    return e;
}
function icon(name){
    const paths={back:"M15 5l-7 7 7 7",next:"M9 5l7 7-7 7",home:"M2 11L12 2l10 9M5 9v12h5v-7h4v7h5V9",book:"M12 6Q8 2 2 5v15q5-3 10 0 5-3 10 0V5q-6-3-10 1v14",search:"M16 16l6 6M18 10a8 8 0 1 1-16 0 8 8 0 1 1 16 0"};
    const svg=document.createElementNS("http://www.w3.org/2000/svg","svg");
    svg.setAttribute("viewBox","0 0 24 24");svg.setAttribute("fill","none");svg.setAttribute("stroke","currentColor");svg.setAttribute("stroke-width","1.7");svg.setAttribute("stroke-linecap","round");svg.setAttribute("aria-hidden","true");
    const path=document.createElementNS(svg.namespaceURI,"path");path.setAttribute("d",paths[name]);svg.append(path);return svg;
}
function navigate(change){past.push({...state,scroll:main.scrollTop});future=[];state={...state,scroll:0,...change};render()}
function step(from,to){if(!from.length)return;to.push({...state,scroll:main.scrollTop});state=from.pop();render()}
function topicButton(topic,index,style="row"){
    const b=node("button",undefined,style+(index===state.topic?" selected":""));
    b.dataset.topic=String(index);b.append(icon("book"),node("span",topic.title));
    b.onclick=()=>navigate({topic:index,term:style==="hit"?state.term:""});
    return b;
}
function highlighted(paragraph,term){
    const p=node("p");const needle=fold(term.trim()),hay=fold(paragraph);
    if(!needle){p.textContent=paragraph;return p;}
    let start=0,at;
    while((at=hay.indexOf(needle,start))>=0){
        p.append(document.createTextNode(paragraph.slice(start,at)),node("mark",paragraph.slice(at,at+needle.length)));
        start=at+needle.length;
    }
    p.append(document.createTextNode(paragraph.slice(start)));
    return p;
}
function picture(src,caption){
    const f=node("figure");const img=node("img");img.src=src;img.alt=caption;img.loading="lazy";
    f.append(img,node("figcaption",caption));return f;
}
function render(){
    const guide=guides[state.lang],ui=guide.ui,topics=guide[kind];
    const title=ui[kind==="editor"?1:0];
    document.documentElement.lang=state.lang==="ZH"?"zh-Hans":state.lang.toLowerCase();
    document.title=title;by("title").textContent=title;
    language.value=state.lang;
    const nav=by("controls");nav.replaceChildren();
    for(const [name,label,fn,disabled] of [["back",ui[4],()=>step(past,future),!past.length],["next",ui[5],()=>step(future,past),!future.length],["home",ui[3],()=>navigate({topic:-1,term:""}),false]]){
        const b=node("button");b.title=label;b.setAttribute("aria-label",label);b.disabled=disabled;b.append(icon(name));b.onclick=fn;nav.append(b);
    }
    input.placeholder=ui[2];input.setAttribute("aria-label",ui[2]);input.value=state.term;
    const list=by("topics");list.replaceChildren(node("b",ui[6]));
    topics.forEach((topic,i)=>list.append(topicButton(topic,i)));
    const article=node("article",undefined,state.topic>=0?"doc":"");
    if(state.topic===-2){
        const hits=topics.map((topic,i)=>({topic,i,matched:[topic.title,...topic.paragraphs].find(p=>fold(p).includes(fold(state.term.trim())))})).filter(x=>x.matched);
        article.append(node("h1",ui[9]+" · "+hits.length));
        if(!hits.length)article.append(node("p",ui[10]));
        for(const hit of hits){
            const b=topicButton(hit.topic,hit.i,"hit");
            b.append(highlighted(hit.matched,state.term));article.append(b);
        }
    }else if(state.topic<0){
        article.append(node("h1",ui[kind==="editor"?8:7]));
        const hero=node("button",undefined,"box guide-hero");hero.dataset.topic="0";
        hero.onclick=()=>navigate({topic:0,term:""});
        const lead=node("div");lead.append(node("strong",topics[0].title),node("p",topics[0].paragraphs[0]));
        const image=node("img");image.src=kind==="editor"?"construction-set.jpg":"day.jpg";image.alt=topics[0].title;
        hero.append(lead,image);article.append(hero,node("h2",ui[6]));
        const grid=node("div",undefined,"grid");topics.forEach((topic,i)=>grid.append(topicButton(topic,i,"tile")));article.append(grid);
    }else{
        const topic=topics[state.topic];
        article.append(node("div",ui[6]+" · "+(state.topic+1)+" / "+topics.length,"eyebrow"),node("h1",topic.title));
        if(topic.image)article.append(picture(topic.image,topic.title));
        for(const paragraph of topic.paragraphs)article.append(highlighted(paragraph,state.term));
        const foot=node("footer");
        if(state.topic>0)foot.append(topicButton(topics[state.topic-1],state.topic-1,"link"));
        if(state.topic+1<topics.length)foot.append(topicButton(topics[state.topic+1],state.topic+1,"link"));
        article.append(foot);
    }
    main.replaceChildren(article);main.scrollTop=state.scroll;
}
for(const key of names){
    const option=node("option",guides[key].name);option.value=key;language.append(option);
}
language.onchange=()=>navigate({lang:language.value,topic:state.topic===-2?-1:state.topic,term:""});
function search(){
    const term=input.value;
    if(state.topic===-2){
        state.term=term;state.scroll=0;
        if(!term.trim())state.topic=-1;
        render();
    }else if(term.trim())navigate({topic:-2,term});
}
input.oninput=event=>{if(!event.isComposing)search()};
input.oncompositionend=search;
document.addEventListener("keydown",event=>{
    if(event.metaKey&&event.key==="f"){input.focus();input.select();event.preventDefault();}
    if(event.key==="Escape"&&document.activeElement===input){navigate({topic:-1,term:""});input.blur();event.preventDefault();}
    if(event.metaKey&&event.key==="[")step(past,future);
    if(event.metaKey&&event.key==="]")step(future,past);
});
by("book").append(icon("book"));by("magnify").append(icon("search"));
render();
