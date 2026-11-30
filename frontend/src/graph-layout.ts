/** Geometria de apresentação. Não calcula propriedades nem caminhos do autômato. */
export interface Point {
  x: number;
  y: number;
}
export interface VisualLink {
  from: number;
  to: number;
  labels: string[];
  active: boolean;
}
export interface Route extends VisualLink {
  key: string;
  d: string;
  start: Point;
  end: Point;
  label: Point;
  control: Point;
  loop: boolean;
}
const radius = 34;
const add = (a: Point, b: Point, k = 1): Point => ({
  x: a.x + b.x * k,
  y: a.y + b.y * k,
});
const unit = (a: Point): Point => {
  const d = Math.hypot(a.x, a.y) || 1;
  return { x: a.x / d, y: a.y / d };
};
const difference = (a: Point, b: Point) => ({ x: a.x - b.x, y: a.y - b.y });
const angleDistance = (a: number, b: number) =>
  Math.abs(Math.atan2(Math.sin(a - b), Math.cos(a - b)));
const angle = (a: Point, b: Point) => Math.atan2(b.y - a.y, b.x - a.x);
export function positionsFor(count: number): Point[] {
  // Usa arranjos pequenos fixos, elipse para grupos médios e grade para os demais.
  if (count === 1) return [{ x: 0, y: 0 }];
  if (count === 2)
    return [
      { x: -145, y: 0 },
      { x: 145, y: 0 },
    ];
  if (count <= 4)
    return Array.from({ length: count }, (_, i) => ({
      x: (i - (count - 1) / 2) * 200,
      y: count === 3 ? (i === 1 ? -65 : 35) : [25, -55, 55, -25][i],
    }));
  if (count <= 12)
    return Array.from({ length: count }, (_, i) => {
      const t = Math.PI + (i / count) * Math.PI * 2;
      return { x: Math.cos(t) * 280, y: Math.sin(t) * 135 };
    });
  const cols = Math.ceil(Math.sqrt(count));
  return Array.from({ length: count }, (_, i) => ({
    x: ((i % cols) - (cols - 1) / 2) * 190 + (Math.floor(i / cols) % 2) * 35,
    y: (Math.floor(i / cols) - (Math.ceil(count / cols) - 1) / 2) * 170,
  }));
}
// Calcula um ponto da curva usada para desenhar e comparar trajetórias.
function quadratic(a: Point, c: Point, b: Point, t: number): Point {
  return {
    x: (1 - t) ** 2 * a.x + 2 * (1 - t) * t * c.x + t * t * b.x,
    y: (1 - t) ** 2 * a.y + 2 * (1 - t) * t * c.y + t * t * b.y,
  };
}
// Indica de que lado de um segmento cai o terceiro ponto. O sinal ajuda a detectar cruzamentos.
function orientation(a: Point, b: Point, c: Point) {
  return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}
export function routesIntersect(a: Route, b: Route): boolean {
  if (a.loop || b.loop) return false;
  // Aproxima curvas por segmentos apenas para pontuar cruzamentos no desenho.
  const samples = (r: Route) =>
    Array.from({ length: 15 }, (_, i) =>
      quadratic(r.start, r.control, r.end, i / 14),
    );
  const left = samples(a),
    right = samples(b);
  for (let i = 1; i < left.length; i++)
    for (let j = 1; j < right.length; j++)
      if (
        orientation(left[i - 1], left[i], right[j - 1]) *
          orientation(left[i - 1], left[i], right[j]) <
          -0.001 &&
        orientation(right[j - 1], right[j], left[i - 1]) *
          orientation(right[j - 1], right[j], left[i]) <
          -0.001
      )
        return true;
  return false;
}

function denseBend(positions: Point[], { from, to }: VisualLink, delta: Point, reciprocal: boolean) {
  const origin = positions[from];
  const length = Math.hypot(delta.x, delta.y);
  const lengthSquared = length * length;
  const marginSquared = (radius + 8) ** 2 * lengthSquared;
  let positive = reciprocal ? 65 : 0, negative = 0;
  for (let i = 0; i < positions.length; i++) {
    if (i === from || i === to) continue;
    const dx = positions[i].x - origin.x, dy = positions[i].y - origin.y;
    const projection = dx * delta.x + dy * delta.y;
    const cross = delta.x * dy - delta.y * dx;
    if (projection <= 0 || projection >= lengthSquared || cross * cross >= marginSquared) continue;
    const t = projection / lengthSquared;
    // O ponto de controle desloca a curva por 2t(1−t) vezes a curvatura.
    const weight = 2 * t * (1 - t);
    const side = cross / length;
    positive = Math.max(positive, (radius + 12 + side) / weight);
    negative = Math.max(negative, (radius + 12 - side) / weight);
  }
  // Rotas recíprocas mantêm normais opostas. Nas demais, estime a folga dos dois lados.
  if (reciprocal || !positive) return positive;
  let positiveGap = Infinity, negativeGap = Infinity;
  for (let i = 0; i < positions.length; i++) {
    if (i === from || i === to) continue;
    const dx = positions[i].x - origin.x, dy = positions[i].y - origin.y;
    const t = (dx * delta.x + dy * delta.y) / lengthSquared;
    if (t <= 0 || t >= 1) continue;
    const side = (delta.x * dy - delta.y * dx) / length;
    const weight = 2 * t * (1 - t);
    const slope = (2 - 4 * t) / length;
    positiveGap = Math.min(positiveGap, (side - weight * positive) ** 2 / (1 + (slope * positive) ** 2));
    negativeGap = Math.min(negativeGap, (side + weight * negative) ** 2 / (1 + (slope * negative) ** 2));
  }
  return negativeGap > positiveGap ? -negative : positive;
}

export function routesFor(positions: Point[], links: VisualLink[]): Route[] {
  // Em grafos densos, uma curva por conexão evita comparar cada trajetória com dezenas de milhares de pontos.
  const detailed = links.length <= 256;
  const routes: Route[] = [],
    ports = positions.map(() => [] as number[]);
  const boxes: { x: number; y: number; w: number }[] = [];
  const connections = new Set(links.map(({ from, to }) => `${from}:${to}`));
  const hasReverse = ({ from, to }: VisualLink) => connections.has(`${to}:${from}`);
  // Reserve primeiro as conexões com menos liberdade; as simples desviam delas.
  const priority = (link: VisualLink) =>
    link.from === link.to ? 0 : hasReverse(link) ? 1 : 2;
  const ordered = [...links].sort((a, b) => priority(a) - priority(b));
  for (const link of ordered) {
    const a = positions[link.from],
      b = positions[link.to],
      key = `${link.from}:${link.to}`;
    const loop = link.from === link.to;
    if (loop) {
      const outward =
        Math.hypot(a.x, a.y) > 1 ? Math.atan2(a.y, a.x) : -Math.PI / 2;
      const vector = (t: number, r: number) => ({
        x: Math.cos(t) * r,
        y: Math.sin(t) * r,
      });
      const start = add(a, vector(outward - 0.55, radius)),
        end = add(a, vector(outward + 0.55, radius + 5));
      const c1 = add(a, vector(outward - 0.7, 125)),
        c2 = add(a, vector(outward + 0.7, 125));
      const label = add(a, vector(outward, 105));
      routes.push({
        ...link,
        key,
        loop,
        d: `M${start.x},${start.y} C${c1.x},${c1.y} ${c2.x},${c2.y} ${end.x},${end.y}`,
        start,
        end,
        control: c1,
        label,
      });
      ports[link.from].push(outward - 0.55, outward + 0.55);
      boxes.push({ ...label, w: link.labels.join(", ").length * 8 + 18 });
      continue;
    }
    const delta = difference(b, a),
      normal = unit({ x: -delta.y, y: delta.x });
    const reciprocal = hasReverse(link);
    // Ida e volta ganham curvas em lados opostos por usarem normais invertidas.
    const bends = detailed
      ? (reciprocal ? [65, 110, 170, 240, 320] : [0, 70, -70, 130, -130, 210, -210, 300, -300])
      : [denseBend(positions, link, delta, reciprocal)];
    let best: Route | null = null,
      bestScore = -Infinity;
    for (const [index, bend] of bends.entries()) {
      const control = add(
        { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2 },
        normal,
        bend,
      );
      // Os terminais seguem a tangente da curva, em vez de dividir um ponto horizontal.
      const start = add(a, unit(difference(control, a)), radius + 2),
        end = add(b, unit(difference(control, b)), radius + 6);
      const candidate = {
        ...link,
        key,
        loop: false,
        start,
        end,
        control,
        label: quadratic(start, control, end, 0.5),
        d: `M${start.x},${start.y} Q${control.x},${control.y} ${end.x},${end.y}`,
      };
      if (!detailed) {
        best = candidate;
        break;
      }
      let closestSquared = (150 + radius) ** 2;
      for (let sample = 1; sample < 24; sample++) {
        const p = quadratic(start, control, end, sample / 24);
        for (let id = 0; id < positions.length; id++) {
          if (id === link.from || id === link.to) continue;
          const q = positions[id];
          const dx = p.x - q.x, dy = p.y - q.y;
          closestSquared = Math.min(closestSquared, dx * dx + dy * dy);
        }
      }
      const clearance = Math.sqrt(closestSquared) - radius;
      const startAngle = angle(a, start),
        endAngle = angle(b, end);
      const portGap = Math.min(
        Math.PI,
        ...ports[link.from].map((t) => angleDistance(t, startAngle)),
        ...ports[link.to].map((t) => angleDistance(t, endAngle)),
      );
      let labelScore = -Infinity;
      const labelWidth = link.labels.join(", ").length * 8 + 18;
      for (const t of [0.5, 0.4, 0.6, 0.3, 0.7]) {
        const p = quadratic(start, control, end, t);
        let score = -Math.abs(t - 0.5) * 8;
        for (const q of positions)
          if (
            Math.abs(p.x - q.x) < labelWidth / 2 + radius + 7 &&
            Math.abs(p.y - q.y) < radius + 20
          )
            score -= 1000;
        for (const q of boxes)
          if (
            Math.abs(p.x - q.x) < (labelWidth + q.w) / 2 + 10 &&
            Math.abs(p.y - q.y) < 30
          )
            score -= 1000;
        if (score > labelScore) {
          labelScore = score;
          candidate.label = p;
        }
      }
      const crossings =
        links.length <= 120
          ? routes.filter((previous) => routesIntersect(candidate, previous))
              .length
          : 0;
      // Prioriza afastar a curva dos nós, das outras setas e dos rótulos.
      const score =
        Math.min(clearance, 35) * 4 +
        (clearance < 8 ? -10000 : 0) +
        (portGap < 0.4 ? -3000 : 0) +
        labelScore -
        index * 3 -
        crossings * 5000;
      if (score > bestScore) {
        bestScore = score;
        best = candidate;
      }
    }
    if (best) {
      routes.push(best);
      if (detailed) {
        ports[link.from].push(angle(a, best.start));
        ports[link.to].push(angle(b, best.end));
        boxes.push({ ...best.label, w: link.labels.join(", ").length * 8 + 18 });
      }
    }
  }
  return routes;
}
export function initialArrow(
  position: Point,
  id: number,
  routes: Route[],
): { d: string; angle: number } {
  // Posiciona a seta inicial no maior espaço angular que estiver livre.
  const occupied: number[] = [];
  for (const route of routes) {
    if (route.from === id) occupied.push(angle(position, route.start));
    if (route.to === id) occupied.push(angle(position, route.end));
  }
  const angles = [
    Math.PI,
    -Math.PI / 2,
    Math.PI / 2,
    0,
    -Math.PI * 0.75,
    Math.PI * 0.75,
    -Math.PI * 0.25,
    Math.PI * 0.25,
  ];
  let chosen = angles[0],
    score = -1;
  for (const candidate of angles) {
    const gap = Math.min(
      Math.PI,
      ...occupied.map((a) => angleDistance(a, candidate)),
    );
    if (gap > score) {
      score = gap;
      chosen = candidate;
    }
  }
  const vector = { x: Math.cos(chosen), y: Math.sin(chosen) };
  const start = add(position, vector, 88),
    end = add(position, vector, radius + 6);
  return { d: `M${start.x},${start.y} L${end.x},${end.y}`, angle: chosen };
}
