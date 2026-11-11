import { StrictMode, useEffect, useRef, useState } from "react";
import { createRoot } from "react-dom/client";
import { Graph } from "./Graph";
import { Info } from "./Info";
import type {
  Automaton,
  Batch,
  Response,
  Slot,
  State,
  Trace,
  TraceEvent,
} from "./types";
import cadeia from "../../examples/cadeia.json?raw";
import pares from "../../examples/pares.json?raw";
import minimo from "../../examples/minimizavel.json?raw";
import alfabetos from "../../examples/alfabetos_diferentes.json?raw";
import "./style.css";

const names: Record<Slot, string> = {
  AF1: "AF1",
  AF2: "AF2",
  RESULT: "Resultado",
};
const examples = [
  {
    title: "AFN-λ · contém pelo menos um a",
    detail: "Múltiplos iniciais e ciclo λ. Rejeita λ e bbb; aceita a e abba.",
    data: cadeia,
  },
  {
    title: "Dois AFDs · pares e termina em b",
    detail:
      "AF1 conta a em quantidade par; AF2 aceita palavras terminadas em b.",
    data: pares,
  },
  {
    title: "Minimização · estados equivalentes",
    detail:
      "Linguagem das palavras não vazias: 4 estados, um inalcançável; mínimo com 2.",
    data: minimo,
  },
  {
    title: "Alfabetos diferentes · a* e b*",
    detail:
      "Prepare o alfabeto comum manualmente. A interseção aceita somente λ.",
    data: alfabetos,
  },
];
const explanations: Record<string, string> = {
  normalize_initial:
    "Cria um novo estado inicial, ligado por λ a cada inicial original. A linguagem é preservada.",
  remove_epsilon:
    "Calcula fechos-λ e reconstrói transições e finais, preservando o reconhecimento sem transições vazias.",
  determinize:
    "Cada estado novo representa um subconjunto de estados originais. O conjunto vazio aparece quando necessário.",
  complete:
    "Preenche transições ausentes com um estado poço. Selecione um segundo autômato para usar a união dos alfabetos.",
  minimize:
    "Descarta inalcançáveis, marca pares distinguíveis e reúne estados equivalentes de um AFD completo.",
  union:
    "Um novo inicial permite seguir qualquer um dos operandos por λ. Basta um deles aceitar a palavra.",
  intersection:
    "Cada estado é um par. A palavra é aceita se os dois componentes terminarem em estados finais.",
  difference:
    "A ordem importa: aceita no primeiro operando e rejeita no segundo. Exige AFDs completos com o mesmo alfabeto.",
  complement:
    "Inverte os estados finais de um AFD completo. O universo considerado é Σ*, para o alfabeto exibido.",
};
async function api(path: string, body?: unknown): Promise<Response> {
  const response = await fetch(
    `/api/${path}`,
    body === undefined
      ? { cache: "no-store" }
      : {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: typeof body === "string" ? body : JSON.stringify(body),
        },
  );
  const text = await response.text();
  let data: Response;
  try {
    data = JSON.parse(text);
  } catch {
    throw new Error(
      `O motor retornou HTTP ${response.status} sem uma resposta JSON. Verifique o console do C.`,
    );
  }
  if (!response.ok || !data.ok)
    throw new Error(
      `${data.error?.message ?? "Falha na operação."}${data.error?.path ? ` Campo: ${data.error.path}.` : ""}`,
    );
  return data;
}
function AutomatonTable({ automaton }: { automaton: Automaton }) {
  return (
    <div className="tables">
      <table>
        <caption>Estados e origem</caption>
        <thead>
          <tr>
            <th>Estado</th>
            <th>Inicial</th>
            <th>Final</th>
            <th>Representa</th>
          </tr>
        </thead>
        <tbody>
          {automaton.nodes.map((node) => (
            <tr key={node.id}>
              <td>
                <code>{node.label}</code>
              </td>
              <td>{node.initial ? "Sim" : "—"}</td>
              <td>{node.final ? "Sim" : "—"}</td>
              <td>{node.origin}</td>
            </tr>
          ))}
        </tbody>
      </table>
      <table>
        <caption>Função de transição</caption>
        <thead>
          <tr>
            <th>Origem</th>
            <th>Símbolo</th>
            <th>Destino</th>
          </tr>
        </thead>
        <tbody>
          {automaton.edges.map((edge) => (
            <tr key={edge.id}>
              <td>{automaton.nodes[edge.from].label}</td>
              <td>
                <code>{edge.symbol === "&" ? "λ" : edge.symbol}</code>
              </td>
              <td>{automaton.nodes[edge.to].label}</td>
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
}
function eventStructure(trace: Trace, event: TraceEvent) {
  const label = (automaton: Automaton | null, id: number) =>
    id < 0 ? "—" : (automaton?.nodes[id]?.label ?? String(id));
  if (event.kind === "product_pair")
    return `(${label(trace.source1, event.left)}, ${label(trace.source2, event.right)}) → ${label(trace.result, event.state)}`;
  if (event.kind === "distinguishable")
    return `(${label(trace.source1, event.left)}, ${label(trace.source1, event.right)}) · marcado`;
  const reference =
    event.kind === "union_operand" || event.kind === "initial_link"
      ? trace.result
      : trace.source1;
  if (event.after.length)
    return `{ ${event.after.map((id) => label(reference, id)).join(", ")} }`;
  if (event.state >= 0)
    return label(trace.result ?? trace.source1, event.state);
  return "—";
}

type Drawer = "files" | "operations" | "inspect" | null;
const operationGroups = [
  {
    title: "Preparar e converter",
    items: [
      ["normalize_initial", "Unificar iniciais"],
      ["remove_epsilon", "Remover transições λ"],
      ["determinize", "Converter para AFD"],
      ["complete", "Completar AFD"],
    ],
  },
  {
    title: "Simplificar e complementar",
    items: [
      ["minimize", "Minimizar AFD"],
      ["complement", "Complemento"],
    ],
  },
  {
    title: "Combinar dois autômatos",
    items: [
      ["union", "União"],
      ["intersection", "Interseção"],
      ["difference", "Diferença"],
    ],
  },
];
const operationLabel = (id: string) =>
  operationGroups.flatMap((g) => g.items).find((i) => i[0] === id)?.[1] ?? id;
function Icon({ name }: { name: string }) {
  const paths: Record<string, React.ReactNode> = {
    files: (
      <>
        <path d="M4 6h6l2 2h8v12H4z" />
        <path d="M8 3h6l3 3" />
      </>
    ),
    operations: (
      <>
        <circle cx="5" cy="6" r="2" />
        <circle cx="19" cy="6" r="2" />
        <circle cx="12" cy="19" r="2" />
        <path d="M5 8v4h14V8M12 12v5" />
      </>
    ),
    inspect: (
      <>
        <circle cx="10" cy="10" r="6" />
        <path d="m15 15 5 5M10 7v6M7 10h6" />
      </>
    ),
    upload: (
      <>
        <path d="M12 16V3m-4 4 4-4 4 4M4 15v6h16v-6" />
      </>
    ),
    close: <path d="m6 6 12 12M6 18 18 6" />,
    play: <path d="m8 4 12 8-12 8z" />,
    pause: (
      <>
        <path d="M8 4v16M16 4v16" />
      </>
    ),
    step: (
      <>
        <path d="m5 5 10 7-10 7zM19 5v14" />
      </>
    ),
    back: (
      <>
        <path d="m19 5-10 7 10 7zM5 5v14" />
      </>
    ),
    reset: (
      <>
        <path d="M4 9a8 8 0 1 1 0 7M4 3v6h6" />
      </>
    ),
    download: (
      <>
        <path d="M12 3v13m-4-4 4 4 4-4M4 17v4h16v-4" />
      </>
    ),
  };
  return (
    <svg
      width="18"
      height="18"
      viewBox="0 0 24 24"
      fill="none"
      stroke="currentColor"
      strokeWidth="1.6"
      strokeLinecap="round"
      strokeLinejoin="round"
      aria-hidden="true"
    >
      {paths[name] ?? paths.inspect}
    </svg>
  );
}
function App() {
  const [state, setState] = useState<State | null>(null),
    [trace, setTrace] = useState<Trace | null>(null);
  const [slot, setSlot] = useState<Slot>("AF1"),
    [second, setSecond] = useState<Slot | "">(""),
    [operation, setOperation] = useState("determinize");
  const [drawer, setDrawer] = useState<Drawer>("files"),
    [detail, setDetail] = useState("states");
  const [mode, setMode] = useState<"automaton" | "trace">("automaton"),
    [snapshot, setSnapshot] = useState<"source1" | "source2" | "result">(
      "source1",
    );
  const [word, setWord] = useState("abba"),
    [batch, setBatch] = useState<Batch | null>(null),
    [batchSource, setBatchSource] = useState<Slot>("AF1");
  const [cursor, setCursor] = useState(0),
    [playing, setPlaying] = useState(false),
    [speed, setSpeed] = useState(850);
  const [busy, setBusy] = useState(false),
    [online, setOnline] = useState(false),
    [error, setError] = useState(""),
    [notice, setNotice] = useState("");
  const upload = useRef<HTMLInputElement>(null),
    wordsFile = useRef<HTMLInputElement>(null),
    actionRef = useRef<HTMLButtonElement | null>(null);
  const binary = ["union", "intersection", "difference"].includes(operation);
  const useSecond = binary || operation === "complete";
  const operand2 = useSecond ? second : "";
  const available = state?.availability.find(
    (a) =>
      a.operation === operation && a.source1 === slot && a.source2 === operand2,
  );
  const event = trace?.events[cursor];
  const inTrace = mode === "trace" && !!trace;
  const shown = inTrace
    ? (trace[snapshot] ?? trace.source1)
    : state?.slots[slot];
  const active =
    inTrace && event
      ? snapshot === "source1"
        ? trace.operation === "word_test" ||
          [
            "epsilon_closure",
            "epsilon_transition",
            "subset",
            "subset_transition",
            "reachable",
            "equivalence_class",
          ].includes(event.kind)
          ? event.after
          : event.kind === "product_pair"
            ? [event.left]
            : []
        : snapshot === "source2"
          ? event.kind === "product_pair"
            ? [event.right]
            : []
          : ["union_operand", "initial_link"].includes(event.kind)
            ? event.after
            : event.state >= 0
              ? [event.state]
              : []
      : [];
  const activeEdges =
    inTrace && trace.operation === "word_test" && snapshot === "source1"
      ? event?.edges
      : [];
  const consume = (data: Response) => {
    setState(data.state);
    setTrace(data.trace);
    setOnline(true);
  };
  useEffect(() => {
    void api("state")
      .then((data) => {
        consume(data);
        if (data.state.slots.AF1) setDrawer(null);
      })
      .catch(() => setOnline(false));
  }, []);
  useEffect(() => {
    if (!playing || !trace) return;
    const timer = window.setInterval(
      () =>
        setCursor((i) => {
          if (i >= trace.events.length - 1) {
            setPlaying(false);
            return i;
          }
          return i + 1;
        }),
      speed,
    );
    return () => clearInterval(timer);
  }, [playing, speed, trace]);
  useEffect(() => {
    const handler = (e: KeyboardEvent) => {
      if (e.key === "Escape" && !e.defaultPrevented) {
        setDrawer(null);
        actionRef.current?.focus();
      }
    };
    window.addEventListener("keydown", handler);
    return () => window.removeEventListener("keydown", handler);
  }, []);
  async function run(path: string, body?: unknown) {
    setBusy(true);
    setError("");
    setNotice("");
    try {
      const data = await api(path, body);
      consume(data);
      if (["import", "operation", "promote", "restore", "state"].includes(path))
        setBatch(null);
      return data;
    } catch (e) {
      setError((e as Error).message);
      return null;
    } finally {
      setBusy(false);
    }
  }
  function toggle(panel: Drawer, e?: React.MouseEvent<HTMLButtonElement>) {
    if (e) actionRef.current = e.currentTarget;
    setDrawer(drawer === panel ? null : panel);
  }
  function chooseSlot(next: Slot) {
    setSlot(next);
    setMode("automaton");
    setPlaying(false);
    setBatch(null);
  }
  async function importText(text: string) {
    const data = await run("import", text);
    if (data) {
      setSlot("AF1");
      setMode("automaton");
      setPlaying(false);
      setCursor(0);
      setDrawer(null);
      setNotice("Autômatos carregados.");
    }
  }
  async function importFile(file?: File) {
    if (!file) return;
    try {
      await importText(await file.text());
    } catch (e) {
      setError((e as Error).message);
    }
  }
  async function testWord(value = word, source = slot) {
    const data = await run("word-test", { source, word: value });
    if (data) {
      setCursor(0);
      setMode("trace");
      setSnapshot("source1");
      setPlaying(true);
      setDrawer(null);
    } else {
      setMode("automaton");
      setPlaying(false);
    }
  }
  async function execute() {
    const data = await run("operation", {
      operation,
      source1: slot,
      source2: operand2,
    });
    if (data) {
      setCursor(0);
      setPlaying(false);
      setSlot("RESULT");
      setMode("trace");
      setSnapshot("result");
      setDrawer(null);
      setNotice(`${operationLabel(operation)} concluída.`);
    }
  }
  async function testFile(file?: File) {
    if (!file) return;
    try {
      const data = await run("file-test", {
        source: slot,
        content: await file.text(),
      });
      if (data?.result) {
        setBatch(data.result);
        setBatchSource(slot);
        setDetail("batch");
        setDrawer("inspect");
      }
    } catch (e) {
      setError((e as Error).message);
    }
  }
  async function download() {
    const data = await run("export", { sources: [slot] });
    for (const file of data?.result?.files ?? []) {
      const url = URL.createObjectURL(
          new Blob([file.content], { type: "application/json" }),
        ),
        link = document.createElement("a");
      link.href = url;
      link.download = file.name;
      link.click();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
    }
  }
  const pageStart = Math.floor(cursor / 20) * 20;
  return (
    <div className="studio">
      <header className="app-header">
        <div className="app-brand">
          <div>
            <strong>Autômatos finitos</strong>
            <span>Simulador · LFA</span>
          </div>
        </div>

        <nav className="main-nav" aria-label="Ferramentas">
          <button
            className={drawer === "files" ? "selected" : ""}
            onClick={(e) => toggle("files", e)}
          >
            <Icon name="files" />
            Arquivos
          </button>
          <button
            className={drawer === "operations" ? "selected" : ""}
            onClick={(e) => toggle("operations", e)}
          >
            <Icon name="operations" />
            Operações
          </button>
          <button
            className={drawer === "inspect" ? "selected" : ""}
            onClick={(e) => toggle("inspect", e)}
          >
            <Icon name="inspect" />
            Detalhes
          </button>
        </nav>
        <div className="connection">
          <i className={online ? "online" : ""} />
          <span>{online ? "Conectado" : "Desconectado"}</span>
          <button
            title="Sincronizar com o motor"
            aria-label="Sincronizar"
            disabled={busy}
            onClick={() => run("state")}
          >
            <Icon name="reset" />
          </button>
        </div>
      </header>
      <div className="workspace">
        {drawer && (
          <aside
            className="drawer"
            aria-label={
              drawer === "files"
                ? "Arquivos"
                : drawer === "operations"
                  ? "Operações"
                  : "Detalhes"
            }
          >
            <div className="drawer-header">
              <div>
                <h2>
                  {drawer === "files"
                    ? "Arquivos"
                    : drawer === "operations"
                      ? "Operações"
                      : "Detalhes"}
                </h2>
              </div>
              <button
                aria-label="Fechar painel"
                onClick={() => {
                  setDrawer(null);
                  actionRef.current?.focus();
                }}
              >
                <Icon name="close" />
              </button>
            </div>
            <div className="drawer-content">
              {drawer === "files" && (
                <>
                  <h3 className="heading-help">
                    Importar JSON{" "}
                    <Info label="Importar autômatos">
                      Um arquivo com automato1 e, opcionalmente, automato2. Uma
                      nova importação substitui a sessão atual.
                    </Info>
                  </h3>
                  <button
                    className="upload-area"
                    disabled={busy}
                    onClick={() => upload.current?.click()}
                    onDragOver={(e) => e.preventDefault()}
                    onDrop={(e) => {
                      e.preventDefault();
                      if (!busy) void importFile(e.dataTransfer.files[0]);
                    }}
                  >
                    <Icon name="upload" />
                    <strong>Selecionar arquivo JSON</strong>
                    <span>ou arraste o arquivo para cá</span>
                  </button>
                  <input
                    hidden
                    ref={upload}
                    type="file"
                    accept=".json,application/json"
                    onChange={(e) => {
                      void importFile(e.target.files?.[0]);
                      e.target.value = "";
                    }}
                  />
                  <h3>Exemplos</h3>
                  <div className="example-list">
                    {examples.map((example, i) => (
                      <div className="example-row" key={i}>
                        <button
                          disabled={busy}
                          onClick={() => importText(example.data)}
                        >
                          {example.title}
                          <span>↗</span>
                        </button>
                        <Info label={example.title}>{example.detail}</Info>
                      </div>
                    ))}
                  </div>
                  <h3 className="heading-help">
                    Gerenciar autômatos{" "}
                    <Info label="Usar resultado e restaurar">
                      Usar resultado copia o autômato gerado para AF1 ou AF2.
                      Restaurar recupera a versão importada, que permanece
                      guardada.
                    </Info>
                  </h3>
                  {(["AF1", "AF2"] as const).map((target) => (
                    <div className="session-row" key={target}>
                      <strong>{target}</strong>
                      <button
                        disabled={busy || !state?.slots.RESULT}
                        onClick={async () => {
                          if (await run("promote", { target })) {
                            chooseSlot(target);
                            setNotice(`Resultado copiado para ${target}.`);
                          }
                        }}
                      >
                        Usar resultado
                      </button>
                      <button
                        disabled={busy || !state?.restorable[target]}
                        onClick={async () => {
                          if (await run("restore", { target })) {
                            chooseSlot(target);
                            setNotice(`${target} restaurado.`);
                          }
                        }}
                      >
                        Restaurar
                      </button>
                    </div>
                  ))}
                </>
              )}
              {drawer === "operations" && (
                <>
                  {operationGroups.map((group) => (
                    <div className="operation-group" key={group.title}>
                      <h3>{group.title}</h3>
                      <div className="operation-grid">
                        {group.items.map(([id, label]) => (
                          <button
                            key={id}
                            className={operation === id ? "selected" : ""}
                            aria-pressed={operation === id}
                            onClick={() => {
                              setOperation(id);
                              setSecond(
                                [
                                  "union",
                                  "intersection",
                                  "difference",
                                ].includes(id) && state?.slots.AF2
                                  ? "AF2"
                                  : "",
                              );
                            }}
                          >
                            {label}
                            {operation === id && <span>✓</span>}
                          </button>
                        ))}
                      </div>
                    </div>
                  ))}
                  <div className="operation-config">
                    <h3 className="heading-help">
                      {operationLabel(operation)}{" "}
                      <Info label={operationLabel(operation)}>
                        {explanations[operation]}
                      </Info>
                    </h3>
                    <label>
                      {" "}
                      {binary ? "Primeiro operando" : "Autômato"}
                      <select
                        value={slot}
                        onChange={(e) => chooseSlot(e.target.value as Slot)}
                      >
                        {(Object.keys(names) as Slot[]).map((id) => (
                          <option value={id} key={id}>
                            {names[id]}
                            {state?.slots[id] ? "" : " · vazio"}
                          </option>
                        ))}
                      </select>
                    </label>
                    {useSecond && (
                      <label>
                        {binary ? "Segundo operando" : "Alfabeto adicional"}
                        <select
                          value={second}
                          onChange={(e) =>
                            setSecond(e.target.value as Slot | "")
                          }
                        >
                          <option value="">
                            {binary
                              ? "Selecione um autômato"
                              : "Manter alfabeto atual"}
                          </option>
                          {(Object.keys(names) as Slot[]).map((id) => (
                            <option value={id} key={id}>
                              {names[id]}
                              {state?.slots[id] ? "" : " · vazio"}
                            </option>
                          ))}
                        </select>
                      </label>
                    )}
                    {operation === "difference" && (
                      <div className="operand-order">
                        {names[slot]} −{" "}
                        {second ? names[second] : "segundo operando"}
                      </div>
                    )}
                    <div
                      className={`precondition ${available?.enabled ? "ready" : ""}`}
                    >
                      {available?.enabled
                        ? "Pronto para executar"
                        : (available?.reason ??
                          "Conecte o motor para verificar as condições.")}
                    </div>
                    <button
                      className="primary full"
                      disabled={busy || !available?.enabled}
                      onClick={execute}
                    >
                      {busy ? "Processando…" : operationLabel(operation)} →
                    </button>
                  </div>
                </>
              )}
              {drawer === "inspect" && (
                <>
                  <div className="detail-tabs">
                    {[
                      ["states", "Dados"],
                      ["json", "JSON"],
                      ["steps", "Passos"],
                      ...(batch ? [["batch", "Palavras"]] : []),
                    ].map(([id, label]) => (
                      <button
                        key={id}
                        className={detail === id ? "selected" : ""}
                        onClick={() => setDetail(id)}
                      >
                        {label}
                      </button>
                    ))}
                  </div>
                  {detail === "states" && shown && (
                    <>
                      <h3>
                        {inTrace ? "Autômato da execução" : names[slot]} ·{" "}
                        {shown.type}
                      </h3>
                      <p className="muted">
                        Σ = {"{"}
                        {shown.definition.alfabeto.join(", ") || "∅"}
                        {"}"} · {shown.nodes.length} estados ·{" "}
                        {shown.edges.length} transições
                      </p>
                      <AutomatonTable automaton={shown} />
                    </>
                  )}
                  {detail === "json" && (
                    <pre>
                      {shown
                        ? JSON.stringify(shown.definition, null, 2)
                        : "Nenhum autômato selecionado."}
                    </pre>
                  )}
                  {detail === "steps" &&
                    (trace ? (
                      <>
                        <h3>
                          {trace.operation === "word_test"
                            ? `Palavra: ${trace.word || "λ"}`
                            : operationLabel(trace.operation)}
                        </h3>
                        <div className="step-help">
                          <Info label="Navegar pelos passos">
                            Selecione uma etapa para destacar no grafo os
                            estados e as transições calculados pelo motor C.
                          </Info>
                        </div>
                        <div className="step-list">
                          {trace.events
                            .slice(pageStart, pageStart + 20)
                            .map((row, i) => (
                              <button
                                key={pageStart + i}
                                className={
                                  cursor === pageStart + i ? "selected" : ""
                                }
                                onClick={() => {
                                  setCursor(pageStart + i);
                                  setMode("trace");
                                  setPlaying(false);
                                }}
                              >
                                <code>{pageStart + i + 1}</code>
                                <div>
                                  <span>{row.message}</span>
                                  <small>{eventStructure(trace, row)}</small>
                                </div>
                              </button>
                            ))}
                        </div>
                        <div className="pagination">
                          <button
                            disabled={!pageStart}
                            onClick={() => {
                              setCursor(pageStart - 20);
                              setPlaying(false);
                            }}
                          >
                            ← Anterior
                          </button>
                          <span>
                            {pageStart + 1}–
                            {Math.min(pageStart + 20, trace.events.length)}
                          </span>
                          <button
                            disabled={pageStart + 20 >= trace.events.length}
                            onClick={() => {
                              setCursor(pageStart + 20);
                              setPlaying(false);
                            }}
                          >
                            Próximos →
                          </button>
                        </div>
                      </>
                    ) : (
                      <p className="muted">
                        Execute uma operação ou teste uma palavra para
                        acompanhar os passos.
                      </p>
                    ))}
                  {detail === "batch" && batch && (
                    <>
                      <h3>Palavras · {names[batchSource]}</h3>
                      <p className="muted">
                        {batch.total} testes · {batch.accepted} aceitas ·{" "}
                        {batch.rejected} rejeitadas · {batch.invalid} inválidas
                      </p>
                      <div className="batch-list">
                        {batch.rows.map((row) => (
                          <button
                            key={row.line}
                            disabled={!row.valid || busy}
                            onClick={() => {
                              setWord(row.word);
                              void testWord(row.word, batchSource);
                            }}
                          >
                            <code>{row.line}</code>
                            <strong>{row.word || "λ"}</strong>
                            <span
                              className={
                                !row.valid
                                  ? "invalid"
                                  : row.accepted
                                    ? "accepted"
                                    : "rejected"
                              }
                              title={row.error?.message}
                            >
                              {!row.valid
                                ? "Inválida"
                                : row.accepted
                                  ? "Aceita"
                                  : "Rejeitada"}
                            </span>
                          </button>
                        ))}
                      </div>
                    </>
                  )}
                  {!shown && detail === "states" && (
                    <p className="muted">
                      Carregue um autômato para consultar os dados.
                    </p>
                  )}
                </>
              )}
            </div>
          </aside>
        )}

        <main className="workspace-main">
          <div className="document-bar">
            <div
              className="document-tabs"
              role="tablist"
              aria-label="Autômatos"
            >
              {(Object.keys(names) as Slot[]).map((id) => (
                <button
                  key={id}
                  role="tab"
                  aria-selected={slot === id}
                  className={slot === id ? "selected" : ""}
                  onClick={() => chooseSlot(id)}
                >
                  {names[id]}
                  <small>
                    {state?.slots[id]
                      ? `${state.slots[id].nodes.length} estados`
                      : "vazio"}
                  </small>
                </button>
              ))}
            </div>
            <button
              className="export-button"
              aria-label="Exportar autômato"
              disabled={busy || !state?.slots[slot]}
              onClick={download}
            >
              <Icon name="download" />
              <span>Exportar</span>
            </button>
          </div>
          <div className="canvas-region">
            <div className="canvas-top">
              <div className="mode-switch">
                <button
                  className={!inTrace ? "selected" : ""}
                  onClick={() => {
                    setMode("automaton");
                    setPlaying(false);
                  }}
                >
                  Autômato
                </button>
                <button
                  className={inTrace ? "selected" : ""}
                  disabled={!trace}
                  onClick={() => setMode("trace")}
                >
                  Execução{trace && <i />}
                </button>
              </div>
              {inTrace ? (
                <div
                  className="snapshot-tabs"
                  aria-label="Visualização da execução"
                >
                  {(["source1", "source2", "result"] as const)
                    .filter((key) => trace[key])
                    .map((key) => (
                      <button
                        key={key}
                        className={snapshot === key ? "selected" : ""}
                        onClick={() => setSnapshot(key)}
                      >
                        {key === "source1"
                          ? "Entrada 1"
                          : key === "source2"
                            ? "Entrada 2"
                            : "Resultado"}
                      </button>
                    ))}
                </div>
              ) : (
                shown && (
                  <span className="canvas-title">
                    {shown.type}
                    {shown.complete ? " completo" : ""}
                  </span>
                )
              )}
            </div>
            {error && (
              <div className="toast error" role="alert">
                <span>{error}</span>
                <button aria-label="Fechar erro" onClick={() => setError("")}>
                  <Icon name="close" />
                </button>
              </div>
            )}
            {notice && !error && (
              <div className="toast" role="status">
                <span>{notice}</span>
                <button aria-label="Fechar aviso" onClick={() => setNotice("")}>
                  <Icon name="close" />
                </button>
              </div>
            )}
            {shown ? (
              <Graph
                automaton={shown}
                active={active}
                edges={activeEdges}
                motionKey={inTrace ? `${trace.operation}:${cursor}` : "idle"}
              />
            ) : (
              <div className="empty-canvas">
                <div className="empty-diagram">
                  <span>q₀</span>
                  <i>→</i>
                  <span className="ghost-final">q₁</span>
                </div>
                <h1>Carregue um autômato</h1>
                <p>Escolha um exemplo ou importe um arquivo JSON.</p>
                <button
                  className="primary"
                  disabled={busy}
                  onClick={() => setDrawer("files")}
                >
                  <Icon name="upload" />
                  Abrir arquivos
                </button>
              </div>
            )}
            <div className="canvas-legend">
              <span>→ Inicial</span>
              <span>◎ Final</span>
              <span>
                <i />
                Ativo
              </span>
            </div>
          </div>
          {inTrace && (
            <section className="playback" aria-label="Reprodução da execução">
              <div className="playback-heading">
                {trace.operation === "word_test" ? (
                  <div
                    className={`word-outcome ${trace.accepted ? "accepted" : "rejected"}`}
                    role="status"
                    aria-live="polite"
                  >
                    <svg
                      width="27"
                      height="27"
                      viewBox="0 0 24 24"
                      fill="none"
                      stroke="currentColor"
                      strokeWidth="1.8"
                      aria-hidden="true"
                    >
                      <circle cx="12" cy="12" r="9" />
                      {trace.accepted ? (
                        <path d="m7 12 3 3 7-7" />
                      ) : (
                        <path d="m8 8 8 8m-8 0 8-8" />
                      )}
                    </svg>
                    <strong>{trace.accepted ? "ACEITA" : "REJEITADA"}</strong>
                    <code title={trace.word}>{trace.word || "λ"}</code>
                    <Info label="Resultado da palavra">
                      Resultado calculado pelo C para a palavra inteira. Use a
                      reprodução para acompanhar como ele foi obtido.
                    </Info>
                  </div>
                ) : (
                  <span>{operationLabel(trace.operation)}</span>
                )}
                {trace.operation === "word_test" && (
                  <div className="trace-word" aria-label="Símbolos da palavra">
                    {trace.word === "" ? (
                      <code>λ</code>
                    ) : (
                      [...(trace.word ?? "")].map((symbol, i) => (
                        <code
                          key={i}
                          className={
                            i === (event?.position ?? 0) - 1
                              ? "current"
                              : i < (event?.position ?? 0)
                                ? "consumed"
                                : ""
                          }
                        >
                          {symbol}
                        </code>
                      ))
                    )}
                  </div>
                )}
                <button
                  onClick={() => {
                    setDetail("steps");
                    setDrawer("inspect");
                  }}
                >
                  Passo a passo ↗
                </button>
              </div>
              <div className="playback-controls">
                <button
                  aria-label="Primeiro passo"
                  onClick={() => {
                    setCursor(0);
                    setPlaying(false);
                  }}
                >
                  <Icon name="reset" />
                </button>
                <button
                  aria-label="Passo anterior"
                  disabled={cursor === 0}
                  onClick={() => {
                    setCursor(cursor - 1);
                    setPlaying(false);
                  }}
                >
                  <Icon name="back" />
                </button>
                <button
                  className="play-button"
                  aria-label={playing ? "Pausar" : "Reproduzir"}
                  onClick={() => {
                    if (cursor >= trace.events.length - 1) setCursor(0);
                    setPlaying(!playing);
                  }}
                >
                  <Icon name={playing ? "pause" : "play"} />
                </button>
                <button
                  aria-label="Próximo passo"
                  disabled={cursor >= trace.events.length - 1}
                  onClick={() => {
                    setCursor(cursor + 1);
                    setPlaying(false);
                  }}
                >
                  <Icon name="step" />
                </button>
                <input
                  aria-label="Passo da execução"
                  type="range"
                  min={0}
                  max={Math.max(0, trace.events.length - 1)}
                  value={cursor}
                  onChange={(e) => {
                    setCursor(Number(e.target.value));
                    setPlaying(false);
                  }}
                />
                <code>
                  {cursor + 1}/{trace.events.length}
                </code>
                <select
                  aria-label="Velocidade"
                  value={speed}
                  onChange={(e) => setSpeed(Number(e.target.value))}
                >
                  <option value={1500}>Lento</option>
                  <option value={850}>Normal</option>
                  <option value={300}>Rápido</option>
                </select>
              </div>
              <p className="step-message" title={event?.message}>
                {event?.message ?? "Operação concluída."}
              </p>
            </section>
          )}
          <section className="simulation-bar" aria-label="Testar palavras">
            <div className="test-title">
              <strong>Testar palavra</strong>
              <span>em {names[slot]}</span>
            </div>
            <form
              onSubmit={(e) => {
                e.preventDefault();
                void testWord();
              }}
            >
              <label className="sr-only" htmlFor="word">
                Palavra
              </label>
              <input
                id="word"
                value={word}
                onChange={(e) => setWord(e.target.value)}
                placeholder="Vazio representa λ"
                spellCheck={false}
                autoComplete="off"
              />
              <button
                className="lambda-button"
                type="button"
                title="Usar palavra vazia"
                onClick={() => setWord("")}
              >
                λ
              </button>
              <button
                className="primary"
                disabled={busy || !state?.slots[slot]}
              >
                {busy ? "Processando…" : "Testar"}
              </button>
            </form>
            <button
              className="text-button file-test"
              aria-label="Testar arquivo de palavras"
              disabled={busy || !state?.slots[slot]}
              onClick={() => wordsFile.current?.click()}
            >
              <Icon name="files" />
              <span>Arquivo .txt</span>
            </button>
            <input
              hidden
              ref={wordsFile}
              type="file"
              accept=".txt,text/plain"
              onChange={(e) => {
                void testFile(e.target.files?.[0]);
                e.target.value = "";
              }}
            />
          </section>
        </main>
      </div>
      <footer className="status-bar">
        <span>
          {shown
            ? `${shown.nodes.length} estados · ${shown.edges.length} transições`
            : "Nenhum autômato carregado"}
        </span>
        <span>
          {shown
            ? `Σ = {${shown.definition.alfabeto.join(", ") || "∅"}}`
            : "JSON · AFN-λ · AFN · AFD"}
        </span>
        <span className="status-hint">
          <Info label="Navegar no grafo">
            Arraste o canvas para mover o grafo. Use a roda do mouse ou os
            botões + e − para ampliar. Clique no percentual para ajustar à tela.
          </Info>
        </span>
        <span>Motor C</span>
      </footer>
    </div>
  );
}
createRoot(document.getElementById("root")!).render(
  <StrictMode>
    <App />
  </StrictMode>,
);
