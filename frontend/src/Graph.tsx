import { useEffect, useId, useMemo, useRef, useState } from "react";
import type { Automaton } from "./types";
import { positionsFor, routesFor, initialArrow } from "./graph-layout";

/** Layout, pan e zoom apenas. Todos os estados e transições vêm do C. */
export function Graph({
  automaton,
  active = [],
  edges = [],
  motionKey = "idle",
}: {
  automaton: Automaton;
  active?: number[];
  edges?: number[];
  motionKey?: string;
}) {
  const container = useRef<HTMLDivElement>(null),
    drag = useRef<{ x: number; y: number; px: number; py: number } | null>(
      null,
    );
  const [size, setSize] = useState({ width: 900, height: 500 }),
    [zoom, setZoom] = useState(1),
    [pan, setPan] = useState({ x: 0, y: 0 });
  const [interacting, setInteracting] = useState(false);
  const marker = useId().replace(/:/g, "");
  // Mede o espaço disponível para ajustar o desenho quando a janela ou o painel muda.
  useEffect(() => {
    const o = new ResizeObserver(([e]) =>
      setSize({ width: Math.max(1, e.contentRect.width), height: Math.max(1, e.contentRect.height) }),
    );
    if (container.current) o.observe(container.current);
    return () => o.disconnect();
  }, []);
  useEffect(() => {
    setPan({ x: 0, y: 0 });
    setZoom(1);
  }, [automaton]);
  const pos = useMemo(
    () => positionsFor(automaton.nodes.length),
    [automaton.nodes.length],
  );
  const routes = useMemo(() => {
    // Símbolos com a mesma origem e destino compartilham a curva apenas no desenho.
    const pairs = new Map<
      string,
      { from: number; to: number; labels: string[]; active: boolean }
    >();
    for (const e of automaton.edges) {
      const key = e.from + ":" + e.to;
      const link = pairs.get(key) ?? {
        from: e.from,
        to: e.to,
        labels: [],
        active: false,
      };
      link.labels.push(e.symbol === "&" ? "λ" : e.symbol);
      pairs.set(key, link);
    }
    return routesFor(pos, [...pairs.values()]);
  }, [automaton, pos]);
  const initials = useMemo(() => {
    const incident = pos.map(() => [] as typeof routes);
    for (const route of routes) {
      incident[route.from].push(route);
      if (!route.loop) incident[route.to].push(route);
    }
    return automaton.nodes.flatMap((node, i) => node.initial ? [{
      id: node.id,
      point: pos[i],
      ...initialArrow(pos[i], node.id, incident[i]),
    }] : []);
  }, [automaton, pos, routes]);
  // Traduz os IDs que o motor percorreu para as curvas agrupadas do SVG.
  const activePairs = new Set(
    edges
      .map((id) => automaton.edges[id])
      .filter(Boolean)
      .map((e) => e.from + ":" + e.to),
  );
  // Inclui rótulos e setas no cálculo da área, para ajustar a vista ao conteúdo.
  const bounds = useMemo(() => [
    ...pos,
    ...routes.flatMap((route) => {
      const halfLabelWidth = route.labels.join(", ").length * 4 + 10;
      return [
        { x: route.label.x - halfLabelWidth, y: route.label.y - 20 },
        { x: route.label.x + halfLabelWidth, y: route.label.y + 10 },
      ];
    }),
    ...initials.map(({ point, angle }) => ({
      x: point.x + Math.cos(angle) * 88,
      y: point.y + Math.sin(angle) * 88,
    })),
    ...routes.flatMap((r) =>
      r.loop
        ? [r.label, r.start, r.end]
        : Array.from({ length: 13 }, (_, i) => {
            const t = i / 12;
            return {
              x:
                (1 - t) ** 2 * r.start.x +
                2 * (1 - t) * t * r.control.x +
                t * t * r.end.x,
              y:
                (1 - t) ** 2 * r.start.y +
                2 * (1 - t) * t * r.control.y +
                t * t * r.end.y,
            };
          }),
    ),
  ].reduce(
    (box, point) => ({
      minX: Math.min(box.minX, point.x),
      maxX: Math.max(box.maxX, point.x),
      minY: Math.min(box.minY, point.y),
      maxY: Math.max(box.maxY, point.y),
    }),
    { minX: Infinity, maxX: -Infinity, minY: Infinity, maxY: -Infinity },
  ), [pos, routes, initials]);
  const minX = bounds.minX - 55, maxX = bounds.maxX + 55;
  const minY = bounds.minY - 50, maxY = bounds.maxY + 50;
  const center = { x: (minX + maxX) / 2, y: (minY + maxY) / 2 };
  const fit = Math.min(
    Math.max(1, size.width - 36) / (maxX - minX),
    Math.max(1, size.height - 80) / (maxY - minY),
    1.25,
  );
  const sceneKey = useMemo(() =>
    automaton.nodes.map((n) => n.label + ":" + n.final).join("|") +
    automaton.edges.map((e) => e.from + ":" + e.to + e.symbol).join("|"),
  [automaton]);
  return (
    <div
      className="graph"
      ref={container}
      data-dense={automaton.edges.length > 150}
      data-interacting={interacting}
    >
      <svg
        role="img"
        aria-label={`Grafo com ${automaton.nodes.length} estados. Os dados estão no painel de detalhes.`}
        viewBox={`0 0 ${size.width} ${size.height}`}
        onPointerDown={(e) => {
          if (e.button !== 0) return;
          setInteracting(true);
          drag.current = { x: e.clientX, y: e.clientY, px: pan.x, py: pan.y };
          e.currentTarget.setPointerCapture(e.pointerId);
        }}
        onPointerMove={(e) => {
          if (drag.current)
            setPan({
              x: drag.current.px + e.clientX - drag.current.x,
              y: drag.current.py + e.clientY - drag.current.y,
            });
        }}
        onPointerUp={() => {
          drag.current = null;
          setInteracting(false);
        }}
        onPointerCancel={() => {
          drag.current = null;
          setInteracting(false);
        }}
        onWheel={(e) =>
          setZoom((z) =>
            Math.max(0.3, Math.min(4, z * (e.deltaY > 0 ? 0.9 : 1.1))),
          )
        }
      >
        <defs>
          <marker
            id={marker}
            viewBox="0 0 10 10"
            refX="8"
            refY="5"
            markerWidth="6"
            markerHeight="6"
            orient="auto"
          >
            <path d="M0 0 L10 5 L0 10z" fill="context-stroke" />
          </marker>
        </defs>
        <g
          className="graph-scene"
          key={sceneKey}
          transform={`translate(${size.width / 2 + pan.x},${size.height / 2 + pan.y}) scale(${fit * zoom}) translate(${-center.x},${-center.y})`}
        >
          {routes.map((route) => {
            const isActive = activePairs.has(route.key);
            return (
              <g
                key={route.key}
                className={`edge ${isActive ? "edge-active" : ""}`}
              >
                <path
                  className="transition-path"
                  d={route.d}
                  pathLength="1"
                  markerEnd={`url(#${marker})`}
                />
                <text
                  x={route.label.x}
                  y={route.label.y - 7}
                  textAnchor="middle"
                >
                  {route.labels.join(", ")}
                </text>
                {isActive && (
                  <circle className="transition-particle" r="4" key={motionKey}>
                    <animateMotion dur="0.65s" path={route.d} fill="freeze" />
                  </circle>
                )}
              </g>
            );
          })}
          {initials.map(({ id, d }) => (
            <path
              key={"initial-" + id}
              className="start-arrow"
              d={d}
              markerEnd={`url(#${marker})`}
            />
          ))}
          {automaton.nodes.map((node, i) => (
            <g
              key={node.id}
              transform={`translate(${pos[i].x},${pos[i].y})`}
              className={`node ${active.includes(node.id) ? "node-active" : ""}`}
            >
              <title>
                {node.label} — {node.origin}
                {node.initial ? " · inicial" : ""}
                {node.final ? " · final" : ""}
              </title>
              <circle r={34} />
              {active.includes(node.id) && (
                <circle key={motionKey} className="arrival-ring" r="38" />
              )}
              {node.final && <circle r={28} className="final-ring" />}
              <text
                textAnchor="middle"
                dy={5}
                style={{ fontSize: node.label.length > 7 ? 10 : 15 }}
              >
                {node.label.length > 9
                  ? node.label.slice(0, 8) + "…"
                  : node.label}
              </text>
            </g>
          ))}
        </g>
      </svg>
      <div className="canvas-tools">
        <button
          aria-label="Diminuir zoom"
          onClick={() => setZoom(Math.max(0.3, zoom / 1.2))}
        >
          −
        </button>
        <button
          title="Ajustar à tela"
          onClick={() => {
            setZoom(1);
            setPan({ x: 0, y: 0 });
          }}
        >
          {Math.round(zoom * 100)}%
        </button>
        <button
          aria-label="Ampliar zoom"
          onClick={() => setZoom(Math.min(4, zoom * 1.2))}
        >
          +
        </button>
      </div>
    </div>
  );
}
