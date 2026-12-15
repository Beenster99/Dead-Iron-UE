// The engine: firing grains from one recording, overlap-added at the revs asked for.
// Runs as an AudioWorklet, or on the page through a ScriptProcessor where worklets can't load.
class Eng extends AudioWorkletProcessor{
 constructor(){super();this.pcm=null;this.m=[];this.on=false;this.p={rpm:600,load:1,speed:1,tone:1,mod:0.15,fade:2,cyl:6,oct:1,sl0:0,sl1:0,hi:1000,lo:400};this.src=-1;this.cm=-1;this.wait=0;this.gr=[];this.seed=7;this.moves=0;this.hunt=0;this.ht=0;
  this.port.onmessage=e=>{const d=e.data;if(d.pcm){this.pcm=d.pcm;this.m=d.marks;this.src=-1;this.gr=[];this.lv()}if(d.p)Object.assign(this.p,d.p);if('on'in d)this.on=d.on}}
 lv(){// each cycle's loudness, and the take's middle level: every firing is brought most of the way to it, so a quiet
  // or loud moment of the recording never jumps out; the rise with the revs is the Level setting's
  const m=this.m,pc=this.pcm,L=[];for(const k of m){let e=0;const a=k[0],b=Math.min(pc.length,a+k[1]);for(let i=a;i<b;i++)e+=pc[i]*pc[i];k[4]=Math.sqrt(e/Math.max(1,b-a))+1e-6;L.push(k[4])}
  L.sort((a,b)=>a-b);this.ref=L[L.length>>1]||0.1}
 rnd(){let x=this.seed;x^=x<<13;x^=x>>>17;x^=x<<5;this.seed=x>>>0;return this.seed/4294967296}
 mark(pos){const m=this.m;let a=0,b=m.length-1;while(a<b){const c=(a+b+1)>>1;if(m[c][0]<=pos)a=c;else b=c-1}return a}
 best(r,from){const m=this.m,want=this.p.load>=0.5?1:0;let bi=0,bc=1e9;for(let i=0;i<m.length;i++){if(i==from)continue;let run=0;for(let k=i;k+1<m.length&&run<12&&m[k+1][0]-m[k][0]<=m[k][1]+2&&Math.abs(Math.log(m[k+1][2]/m[i][2]))<0.08;k++)run++;const c=Math.abs(Math.log(r/m[i][2]))+(m[i][3]!=want?0.03:0)+0.04*(1-run/12)+this.rnd()*0.01;if(c<bc){bc=c;bi=i}}this.moves++;return bi}
 step(){// the next firing to play, and where the read point goes after it
  const p=this.p,m=this.m,rr=p.rpm/p.oct;const top=rr>p.hi*0.97;
  if(this.src<0){this.cm=top?this.mark(p.sl0):this.best(rr,-1);this.src=m[this.cm][0]}
  const c=this.cm,mk=m[c],fir=sampleRate*120/(mk[2]*p.cyl);const g={pos:this.src-fir*p.fade/2,len:fir*p.fade,t:0,rate:p.tone,amp:Math.min(4,Math.pow(this.ref/mk[4],0.85))*(1+(this.rnd()*2-1)*p.mod*0.3)};
  this.src+=fir;
  if(this.src>=mk[0]+mk[1]){const nx=c+1<m.length&&m[c+1][0]-mk[0]<=mk[1]+2?c+1:-1;
   if(top){if(this.src>=p.sl1||nx<0){this.cm=this.mark(p.sl0);this.src=m[this.cm][0]}else this.cm=nx}
   else if(nx>=0&&Math.abs(Math.log(rr/m[nx][2]))<0.10)this.cm=nx;
   else{this.cm=this.best(rr,c);this.src=m[this.cm][0]}}
  return g}
 process(_,outs){const o=outs[0][0],pcm=this.pcm,p=this.p;if(!pcm||!this.m.length){o.fill(0);return true}
  for(let i=0;i<o.length;i++){
   if(this.on){this.wait--;if(this.wait<=0){const g=this.step();this.gr.push(g);
     this.ht+=1/48000*0;const per=sampleRate*120/(p.rpm*p.cyl)/p.speed;this.wait+=per*(1+(this.rnd()*2-1)*p.mod*0.06);g.norm=per/(g.len*0.5)}}
   let v=0;for(let k=this.gr.length-1;k>=0;k--){const g=this.gr[k];const x=g.t/g.len;if(x>=1){this.gr.splice(k,1);continue}
    const sp=g.pos+g.t*g.rate,ip=Math.floor(sp),fr=sp-ip;const s=ip>=0&&ip+1<pcm.length?pcm[ip]*(1-fr)+pcm[ip+1]*fr:0;
    v+=s*(0.5-0.5*Math.cos(2*Math.PI*x))*g.amp*Math.min(g.norm,4);g.t+=1}
   o[i]=v}
  this.port.postMessage({moves:this.moves});return true}}
registerProcessor('eng',Eng);
