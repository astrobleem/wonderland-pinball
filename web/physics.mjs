// Pure game state: no DOM, renderer, audio, storage or hardware assumptions.
// Model units are scaled as 0.56 m per unit by the renderer; x across table, z toward player.
export const STEP = 1/240, BALL_R=.024, PIVOT_Z=.87, FLIP_LEN=.18;
const clamp=(v,a,b)=>Math.min(b,Math.max(a,v));
const hypot=Math.hypot;
const signs=[-1,1];
const rest=[.43,Math.PI-.43], high=[-.69,Math.PI+.69];
export const bumpers=[[-.19,-.38,.079],[.20,-.38,.079],[0,-.15,.079]];
export const RAMP_PATH=[[-.4,.035,.12],[-.39,.10,-.11],[-.36,.12,-.34],[-.27,.15,-.59],[-.1,.17,-.75],[.14,.15,-.70],[.26,.11,-.50],[.30,.075,-.20],[.36,.032,.07]];
const rampSegments=RAMP_PATH.slice(1).map((b,i)=>hypot(b[0]-RAMP_PATH[i][0],b[2]-RAMP_PATH[i][2]));const rampLength=rampSegments.reduce((a,b)=>a+b,0);
const targets=[[.355,-.18],[.355,-.08],[.355,.02]];
// Boundaries and solids correspond to the visible playfield rails.
// The open front center and outlanes lead to the drain.
const walls=[
[-.470,-.75,-.470,1.025], [.477,-.75,.477,1.015],
[-.470,-.75,-.40,-.95],[-.40,-.95,-.19,-1.035],[-.19,-1.035,.22,-1.035],[.22,-1.035,.44,-.92],[.44,-.92,.477,-.75],
[.403,.98,.403,-.61], // shooter-lane partition
[.403,-.61,.423,-.83],
[-.455,.66,-.30,.82], [.403,.66,.30,.82],
[-.42,.39,-.30,.62],[-.30,.62,-.42,.73],
[.42,.39,.30,.62],[.30,.62,.42,.73]
];
const slings=[[-.42,.39,-.30,.62],[.42,.39,.30,.62]];
const posts=[[-.33,.25,.038],[.30,.24,.038],[-.29,-.84,.039],[.30,-.80,.04],[0,-.62,.04],[-.35,-.57,.040],[-.42,.03,.033],[.38,-.59,.029],[-.23,.05,.035],[.24,.03,.030]];
const lanePoints=[-.25,0,.25];
const event=(s,type,data={})=>s.events.push({type,...data});
function score(s,amount,type){s.score+=amount*s.mult;s.high=Math.max(s.high,s.score);if(type)event(s,type,{score:s.score,amount:amount*s.mult})}
function ready(s){s.mode='ready';s.ball={x:.445,z:.93,vx:0,vz:0};s.charge=0;s.charging=false;s.inShooter=true;s.still=0;s.lastX=s.ball.x;s.lastZ=s.ball.z;s.lanes=0;s.lastZcross=s.ball.z;s.ramp=null;s.rampHeight=0;s.rampCooldown=0;s.hitCooldown=0;s.targetCooldown=0;s.cooldown=0}
export function createGame(highScore=0){const s={score:0,high:Number.isFinite(highScore)?Math.max(0,highScore):0,balls:3,mult:1,bonus:0,mode:'attract',priorMode:'ready',charge:0,charging:false,inShooter:true,ball:{x:.445,z:.93,vx:0,vz:0},angles:[...rest],held:[false,false],flipperVel:[0,0],targets:0,lanes:0,bumperMask:0,events:[],elapsed:0,hitCooldown:0,targetCooldown:0,cooldown:0,ramp:null,rampHeight:0,rampCooldown:0,still:0,lastX:.445,lastZ:.93,lastZcross:.93};return s}
export function newGame(s){const hi=s.high;Object.assign(s,createGame(hi));ready(s);event(s,'newgame')}
export function setFlipper(s,index,pressed){if(index<0||index>1)return;if(pressed&&!s.held[index]&&s.mode!=='paused')event(s,'flipper',{side:index});s.held[index]=!!pressed}
export function charge(s,on){if(s.mode==='attract'||s.mode==='gameover'){if(on)newGame(s);else return}if(s.mode!=='ready')return;if(on){s.charging=true;return}if(!s.charging)return;const power=.34+.66*s.charge;s.charging=false;s.charge=0;s.mode='playing';s.ball.vx=0;s.ball.vz=-(1.72+3.0*power);s.inShooter=true;s.lastZcross=s.ball.z;event(s,'plunger',{power})}
export function pause(s){if(s.mode==='paused'){s.mode=s.priorMode;event(s,'resume')}else if(s.mode==='ready'||s.mode==='playing'){s.priorMode=s.mode;s.mode='paused';s.held=[false,false];s.charging=false;s.charge=0;event(s,'pause')}}
export function getFlipper(s,index){const theta=s.angles[index],x=signs[index]*.215,z=PIVOT_Z;return {x,z,tx:x+Math.cos(theta)*FLIP_LEN,tz:z+Math.sin(theta)*FLIP_LEN,theta,omega:s.flipperVel[index]}}
function nearest(b,ax,az,bx,bz){const dx=bx-ax,dz=bz-az,l=dx*dx+dz*dz;const t=clamp(((b.x-ax)*dx+(b.z-az)*dz)/(l||1),0,1);const x=ax+dx*t,z=az+dz*t;return {nx:b.x-x,nz:b.z-z,t,x,z}}
function collideLine(b,seg,r=BALL_R,restitution=.80){let p=nearest(b,...seg);let d=hypot(p.nx,p.nz);if(d>=r)return false;let nx,nz;if(d<1e-7){nx=seg[1]-seg[3];nz=seg[2]-seg[0];let n=hypot(nx,nz)||1;nx/=n;nz/=n;if(b.vx*nx+b.vz*nz>0){nx=-nx;nz=-nz}}else{nx=p.nx/d;nz=p.nz/d}b.x+=nx*(r-d+.0001);b.z+=nz*(r-d+.0001);const vn=b.vx*nx+b.vz*nz;if(vn<0){b.vx-=nx*vn*(1+restitution);b.vz-=nz*vn*(1+restitution);return true}return false}
function circle(b,x,z,r,e=.9,kick=0){let dx=b.x-x,dz=b.z-z,d=hypot(dx,dz),rr=r+BALL_R;if(d>=rr)return false;let nx=d>1e-7?dx/d:0,nz=d>1e-7?dz/d:-1;b.x=x+nx*(rr+.0001);b.z=z+nz*(rr+.0001);let v=b.vx*nx+b.vz*nz;if(v<0){b.vx-=nx*v*(1+e);b.vz-=nz*v*(1+e);if(kick){b.vx+=nx*kick;b.vz+=nz*kick}return true}return false}
function flipHit(s,i){const b=s.ball,f=getFlipper(s,i),p=nearest(b,f.x,f.z,f.tx,f.tz);let d=hypot(p.nx,p.nz),rr=BALL_R+.026;if(d>=rr)return;const nx=d>1e-7?p.nx/d:0,nz=d>1e-7?p.nz/d:-1;b.x+=nx*(rr-d+.0002);b.z+=nz*(rr-d+.0002);
const armx=p.x-f.x,armz=p.z-f.z,sx=-armz*f.omega,sz=armx*f.omega,vn=(b.vx-sx)*nx+(b.vz-sz)*nz;
if(vn<0){b.vx-=nx*vn*1.76;b.vz-=nz*vn*1.76;if(s.held[i]&&Math.abs(f.omega)>1){b.vz-=1.5+2.7*p.t;b.vx+=-signs[i]*(.16+.75*p.t)}if(s.hitCooldown<=0){event(s,'flipperhit',{side:i});s.hitCooldown=.11}}}
function drain(s){s.bonus+=50*(1+(s.targets===7?1:0));score(s,s.bonus,'bonus');s.bonus=0;--s.balls;event(s,'drain');if(s.balls<=0){s.mode='gameover';s.held=[false,false];event(s,'gameover',{score:s.score});return}ready(s)}
export function step(s,dt=STEP){
if(s.mode==='paused')return;
s.elapsed+=dt;s.hitCooldown=Math.max(0,s.hitCooldown-dt);s.targetCooldown=Math.max(0,s.targetCooldown-dt);s.cooldown=Math.max(0,s.cooldown-dt);s.rampCooldown=Math.max(0,s.rampCooldown-dt);
for(let i=0;i<2;i++){const old=s.angles[i],goal=s.held[i]?high[i]:rest[i];const max=(s.held[i]?20:13)*dt;s.angles[i]+=clamp(goal-old,-max,max);s.flipperVel[i]=(s.angles[i]-old)/dt}
if(s.mode==='ready'){if(s.charging)s.charge=clamp(s.charge+dt/1.25,0,1);return}
if(s.mode!=='playing')return;
const b=s.ball,oldz=b.z;
if(s.ramp){s.ramp.distance+=s.ramp.speed*dt;const traveled=s.ramp.distance;if(traveled>=rampLength){s.ramp=null;s.rampHeight=0;s.rampCooldown=.65;b.x=.36;b.z=.10;b.vx=-.16;b.vz=1.1;score(s,350,'rampbonus');s.bonus+=75;return}
let rem=traveled,i=0;while(i<rampSegments.length-1&&rem>rampSegments[i]){rem-=rampSegments[i];i++}
const a=RAMP_PATH[i],c=RAMP_PATH[i+1],t=rem/rampSegments[i];b.x=a[0]+(c[0]-a[0])*t;b.z=a[2]+(c[2]-a[2])*t;s.rampHeight=a[1]+(c[1]-a[1])*t;b.vx=0;b.vz=0;return}

b.vz+=1.10*dt;const friction=Math.exp(-.23*dt);b.vx*=friction;b.vz*=friction;
let speed=hypot(b.vx,b.vz);if(speed>6.2){b.vx*=6.2/speed;b.vz*=6.2/speed}
b.x+=b.vx*dt;b.z+=b.vz*dt;
// A shooter's lane opens into the upper loop. The curved guide changes the
// travel direction only while the ball is actually in the launcher channel.
if(s.inShooter){b.x=.445;b.vx=0;if(b.z<-.88){b.x=.401;b.z=-.895;b.vx=-Math.max(.9,Math.abs(b.vz)*.68);b.vz=Math.abs(b.vz)*.20;s.inShooter=false;score(s,25,'lane')}else if(b.z>.98&&b.vz>0){ready(s);return}else return;}
if(s.rampCooldown===0&&oldz>.12&&b.z<=.12&&Math.abs(b.x+.4)<.048&&b.vz<-.67){s.ramp={distance:0,speed:clamp(-b.vz,1.25,2.4)};s.rampHeight=.035;event(s,'rampshot');return}
for(let i=0;i<walls.length;i++){
 const hit=collideLine(b,walls[i]);if(hit&&i>=walls.length-4&&s.cooldown<=0){const sl=(i<walls.length-2)?1:-1;b.vx+=sl*.6;b.vz-=.85;score(s,25,'bumper');s.cooldown=.12}
}
for(let i=0;i<bumpers.length;i++){const [x,z,r]=bumpers[i];if(circle(b,x,z,r,1.0,.85)&&s.cooldown<=0){score(s,100,'bumper');s.bumperMask|=1<<i;s.bonus+=25;s.cooldown=.08;event(s,'bumperlight',{index:i});if(s.bumperMask===7){s.bumperMask=0;s.mult=Math.min(5,s.mult+1);score(s,750,'cheshire');event(s,'multiplier',{value:s.mult})}}}
for(const [x,z,r] of posts)circle(b,x,z,r,.71);
for(let i=0;i<targets.length;i++){if(s.targets&(1<<i))continue;const [x,z]=targets[i];if(circle(b,x,z,.032,.83)&&s.targetCooldown<=0){s.targets|=1<<i;score(s,200,'target');s.bonus+=50;s.targetCooldown=.12;event(s,'targetlight',{index:i});if(s.targets===7){s.targets=0;s.mult=Math.min(5,s.mult+1);score(s,1000,'cheshire');event(s,'multiplier',{value:s.mult})}}}
if(oldz>-.91&&b.z<=-.91){for(let i=0;i<lanePoints.length;i++)if(Math.abs(b.x-lanePoints[i])<.095&&!(s.lanes&(1<<i))){s.lanes|=1<<i;score(s,75,'lane');event(s,'lanelight',{index:i});if(s.lanes===7){s.lanes=0;score(s,500,'cheshire')}}}
flipHit(s,0);flipHit(s,1);
if(!s.inShooter&&b.z>1.065){drain(s);return}
if(!Number.isFinite(b.x+b.z+b.vx+b.vz)||Math.abs(b.x)>.68||b.z<-1.24||b.z>1.22){drain(s);return}
if(hypot(b.vx,b.vz)<.035&&hypot(b.x-s.lastX,b.z-s.lastZ)<.00025){s.still+=dt;if(s.still>1.35){b.vx=(b.x>0?-.28:.28);b.vz=.34;s.still=0}}else s.still=0;s.lastX=b.x;s.lastZ=b.z;
}
export function takeEvents(s){return s.events.splice(0)}
