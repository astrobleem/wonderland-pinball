import assert from 'node:assert/strict';
import {createGame,newGame,charge,step,setFlipper,pause,getFlipper,takeEvents,STEP} from './physics.mjs';
let s=createGame(123); newGame(s);assert.equal(s.mode,'ready');assert.equal(s.high,123);
charge(s,true);for(let i=0;i<240;i++)step(s);assert(s.charge>.79);
charge(s,false);assert.equal(s.mode,'playing');assert(s.ball.vz<-3.5);
let scored=false,launched=false;for(let i=0;i<2400&&s.mode==='playing';i++){step(s);if(s.score>0)scored=true; if(!s.inShooter)launched=true;assert(Number.isFinite(s.ball.x+s.ball.z));}
assert(launched);assert(scored);
newGame(s);charge(s,true);charge(s,false);s.inShooter=false;s.ball={x:-.19,z:-.50,vx:0,vz:1.2};for(let i=0;i<20;i++)step(s);assert(s.score>=100);assert(s.ball.vz<0);
newGame(s);setFlipper(s,0,true);for(let i=0;i<30;i++)step(s);assert(getFlipper(s,0).theta<-.5);
setFlipper(s,0,false);for(let i=0;i<80;i++)step(s);assert(Math.abs(getFlipper(s,0).theta-.43)<1e-8);
charge(s,true);charge(s,false);s.inShooter=false;s.ball={x:-.10,z:.79,vx:0,vz:1.5};setFlipper(s,0,true);let hit=false;for(let i=0;i<40;i++){step(s);if(s.ball.vz<-.2)hit=true}assert(hit,'flipper actually reverses moving ball');
pause(s);let snapshot=JSON.stringify(s.ball);for(let i=0;i<100;i++)step(s);assert.equal(JSON.stringify(s.ball),snapshot);pause(s);assert.equal(s.mode,'playing');
for(let i=0;i<3;i++){s.mode='playing';s.inShooter=false;s.ball={x:0,z:1.065,vx:0,vz:1};step(s);}
assert.equal(s.mode,'gameover');assert.equal(s.balls,0);assert(takeEvents(s).some(e=>e.type==='gameover'));
newGame(s);charge(s,true);for(let i=0;i<240;i++)step(s);charge(s,false);
let seed=7;for(let i=0;i<20000;i++){seed=(seed*109+89)%32768;if(i%130===0)setFlipper(s,0,!!(seed&1));if(i%131===0)setFlipper(s,1,!!(seed&8));if(s.mode==='ready'){charge(s,true);if(s.charge>.75)charge(s,false)}if(s.mode==='gameover')newGame(s);step(s);assert(Number.isFinite(s.ball.x+s.ball.z+s.ball.vx+s.ball.vz));}
console.log('PASS fixed-step launch, score, bumper, flipper stroke and actual reversal, pause, three drains, game restart, 20k steps');
const r=createGame();newGame(r);charge(r,true);charge(r,false);r.inShooter=false;r.ball={x:-.4,z:.125,vx:0,vz:-2};for(let i=0;i<8;i++)step(r);assert(r.ramp);let maxH=0;for(let i=0;i<900&&r.ramp;i++){step(r);maxH=Math.max(maxH,r.rampHeight)}assert(!r.ramp&&maxH>.15&&r.score>=350);console.log('PASS raised ramp entry, physical-height traversal, score and exit');
