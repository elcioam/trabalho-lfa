import assert from 'node:assert/strict';
import { positionsFor, routesFor, initialArrow, routesIntersect } from '../frontend/src/graph-layout.ts';

// Grafos pequenos e densos exercitam laços, arestas de ida e volta e setas iniciais.
let checks=0;
for(let count=2;count<=8;count++){
 const points=positionsFor(count);
 const links=[];
 for(let a=0;a<count;a++)for(let b=0;b<count;b++)links.push({from:a,to:b,labels:['a','b'],active:false});
 const routes=routesFor(points,links);
 assert.equal(routes.length,count*count);checks++;
 assert.equal(new Set(routes.map(r=>r.d)).size,routes.length);checks++;
 for(const route of routes){
  assert.ok(!/NaN|Infinity/.test(route.d));checks++;
  const p=points[route.to];assert.ok(Math.abs(Math.hypot(route.end.x-p.x,route.end.y-p.y)-40)<1e-6||route.loop);checks++;
  if(!route.loop){const reverse=routes.find(r=>r.from===route.to&&r.to===route.from);assert.ok(Math.hypot(route.control.x-reverse.control.x,route.control.y-reverse.control.y)>50);checks++;}
 }
 for(let id=0;id<count;id++){const arrow=initialArrow(points[id],id,routes);assert.ok(!routes.some(r=>r.d===arrow.d));checks++;}
}
// A mesma conexão agrega símbolos num só traço; o gráfico não duplica arestas.
const p=positionsFor(2),links=[{from:0,to:1,labels:['a','b','λ'],active:false},{from:1,to:0,labels:['a'],active:false}];
const routes=routesFor(p,links);assert.equal(routes.length,2);assert.ok(routes[0].control.y*routes[1].control.y<0);checks+=2;
// Uma segunda montagem confere portas de chegada distintas e cruzamentos evitáveis.
const sample=[[0,1],[0,2],[1,1],[1,2],[2,1],[2,2],[3,3]].map(([from,to])=>({from,to,labels:['a'],active:false}));
const routed=routesFor(positionsFor(4),sample);
const incoming=routed.filter(r=>r.to===2&&!r.loop);assert.ok(Math.hypot(incoming[0].end.x-incoming[1].end.x,incoming[0].end.y-incoming[1].end.y)>=14);checks++;
for(let i=0;i<routed.length;i++)for(let j=i+1;j<routed.length;j++){assert.ok(!routesIntersect(routed[i],routed[j]),`Cruzamento evitável entre ${routed[i].key} e ${routed[j].key}`);checks++;}
// O limite de transições pode ser atingido com o limite padrão de estados.
const largePositions = positionsFor(512);
const largeLinks = largePositions.flatMap((_, from) =>
 Array.from({ length: 16 }, (_, i) => ({
  from, to: (from + (i < 8 ? i + 1 : 7 - i) + 512) % 512,
  labels: ['a'], active: false,
 })),
);
const largeRoutes = routesFor(largePositions, largeLinks);
const largeByKey = new Map(largeRoutes.map(route => [route.key, route]));
assert.equal(largeByKey.size, 8192); checks++;
for (const route of largeRoutes) {
 const reverse = largeByKey.get(`${route.to}:${route.from}`);
 assert.ok(!/NaN|Infinity/.test(route.d) && reverse && reverse.d !== route.d);
 checks++;
}
const shortcuts = [9, 12].map(to => ({ from: 0, to, labels: ['a'], active: false }));
const shortcutRoutes = routesFor(largePositions, [...largeLinks.slice(0, -2), ...shortcuts]);
for (const { from, to } of shortcuts) {
 const { start, control, end } = shortcutRoutes.find(route => route.from === from && route.to === to);
 const otherStates = largePositions.filter((_, id) => id !== from && id !== to);
 for (let i = 0; i <= 200; i++) {
  const t = i / 200, u = 1 - t;
  const x = u * u * start.x + 2 * u * t * control.x + t * t * end.x;
  const y = u * u * start.y + 2 * u * t * control.y + t * t * end.y;
  assert.ok(otherStates.every(point => Math.hypot(x - point.x, y - point.y) >= 34), `Conexão ${from}→${to} passa por outro estado`);
  checks++;
 }
}
console.log(`OK: ${checks} verificações de geometria; ida/volta separadas, rotas únicas, terminais recortados e iniciais independentes.`);
