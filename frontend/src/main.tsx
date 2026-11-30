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
const alphabetText = (symbols: string[]) =>
  symbols.length ? `{${symbols.join(", ")}}` : "∅";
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
    "Gera um AFD por pares. Um par é final quando pelo menos um componente é final. Use dois AFDs completos com o mesmo alfabeto.",
  union_epsilon:
    "Cria um inicial com transições λ para os dois operandos. Aceita AFNs e alfabetos diferentes e gera um AFN-λ.",
  intersection:
    "Cada estado é um par. A palavra é aceita se os dois componentes terminarem em estados finais.",
  difference:
    "A ordem importa: aceita no primeiro operando e rejeita no segundo. Exige AFDs completos com o mesmo alfabeto.",
  complement:
    "Inverte os estados finais de um AFD completo. O universo considerado é Σ*, para o alfabeto exibido.",
};
class MotorConnectionError extends Error {}

// Envia o texto importado sem reconstruir o JSON para que o C confira suas chaves.
async function api(path: string, body?: unknown): Promise<Response> {
  const { response, text } = await fetch(
    `/api/${path}`,
    body === undefined
      ? { cache: "no-store" }
      : {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: typeof body === "string" ? body : JSON.stringify(body),
        },
  ).then(async (response) => ({ response, text: await response.text() }))
    .catch(() => {
      throw new MotorConnectionError("Não foi possível conectar ao motor. Verifique se o servidor está em execução.");
    });
  let data: Response;
  try {
    data = JSON.parse(text);
    if (typeof data?.ok !== "boolean") throw new Error();
  } catch {
    throw new MotorConnectionError(
      `O motor retornou HTTP ${response.status} sem uma resposta válida da API. Verifique o console do C.`,
    );
  }
  if (!response.ok || !data.ok)
    throw new Error(
      `${data.error?.message ?? "Falha na operação."}${data.error?.path ? ` Campo: ${data.error.path}.` : ""}`,
    );
  return data;
}
// Lê arquivos como UTF-8 e sinaliza problemas de codificação antes de enviá-los.
async function readUtf8(file: File) {
  const bytes = await file.arrayBuffer();
  try {
    return new TextDecoder("utf-8", { fatal: true, ignoreBOM: true }).decode(bytes);
  } catch {
    throw new Error("O arquivo tem bytes inválidos. Salve-o com a codificação UTF-8 e tente novamente.");
  }
}
// Mostra os estados e as transições recebidos do motor em formato tabular.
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
// Interpreta os IDs do evento no autômato correspondente à fotografia do rastro.
function eventStructure(trace: Trace, event: TraceEvent) {
  const label = (automaton: Automaton | null, id: number) =>
    id < 0 ? "—" : (automaton?.nodes[id]?.label ?? String(id));
  if (event.kind === "product_pair")
    return `(${label(trace.source1, event.left)}, ${label(trace.source2, event.right)}) → ${label(trace.result, event.state)}`;
  if (event.kind === "distinguishable")
    return `(${label(trace.source1, event.left)}, ${label(trace.source1, event.right)}) · marcado`;
  const reference = ["initial_link", "union_operand"].includes(event.kind)
    ? trace.result
    : trace.source1;
  if (event.after.length)
    return `{ ${event.after.map((id) => label(reference, id)).join(", ")} }`;
  if (["word_step", "word_result", "subset", "subset_transition", "epsilon_transition"].includes(event.kind))
    return "∅";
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
    title: "Combinar dois AFDs",
    items: [
      ["union", "União de AFDs"],
      ["intersection", "Interseção"],
      ["difference", "Diferença"],
    ],
  },
  { title: "Outras construções", items: [["union_epsilon", "União via λ"]] },
];
const binaryOperations = ["union", "intersection", "difference", "union_epsilon"];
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
    file: <path d="M6 3h8l4 4v14H6zM14 3v5h4M9 12h6M9 16h6" />,
    paste: <path d="M9 5H6v16h12V5h-3M9 3h6v4H9zM9 12h6m-6 4h6" />,
    arrow: <path d="M5 12h14m-5-5 5 5-5 5" />,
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
// Coordena sessão, painéis, seleção de operandos e reprodução dos eventos retornados pelo C.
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
    uploadButton = useRef<HTMLButtonElement>(null),
    wordsFile = useRef<HTMLInputElement>(null),
    actionRef = useRef<HTMLButtonElement | null>(null);
  const confirmImport = useRef<HTMLButtonElement>(null);
  const [pendingImport, setPendingImport] = useState<{ name: string; data: File | string } | null>(null);
  const [pasteMode, setPasteMode] = useState(false);
  const [jsonDraft, setJsonDraft] = useState("");
  const [dragging, setDragging] = useState(false);
  const [importError, setImportError] = useState("");
  const [exportFeedback, setExportFeedback] = useState<{ text: string; failed?: boolean } | null>(null);
  const loadedSlots = (Object.keys(names) as Slot[]).filter((id) => state?.slots[id]);
  const binary = binaryOperations.includes(operation);
  const useSecond = binary || operation === "complete";
  const operand2 = useSecond ? second : "";
  // As pré-condições vêm da resposta do motor para esta combinação de operandos.
  const available = state?.availability.find(
    (a) =>
      a.operation === operation && a.source1 === slot && a.source2 === operand2,
  );
  const event = trace?.events[cursor];
  const inTrace = mode === "trace" && !!trace;
  // Durante a reprodução, usa o autômato da época da execução em vez do espaço atual.
  const shown = inTrace
    ? (trace[snapshot] ?? trace.source1)
    : state?.slots[slot];
  // Seleciona IDs para desenhar o destaque. Os conjuntos já foram calculados no C.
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
          : ["initial_link", "union_operand"].includes(event.kind)
            ? event.after
            : event.state >= 0
              ? [event.state]
              : []
      : [];
  const activeEdges =
    inTrace && trace.operation === "word_test" && snapshot === "source1"
      ? event?.edges
      : [];
  // A aplicação é a fonte do estado. A tela substitui os dados após uma resposta válida.
  const consume = (data: Response) => {
    setState(data.state);
    setTrace(data.trace);
    const lastStep = Math.max(0, (data.trace?.events.length ?? 0) - 1);
    setCursor((current) => Math.min(current, lastStep));
    setSnapshot((current) => data.trace?.[current] ? current : "source1");
    if (!data.trace) {
      setMode("automaton");
      setPlaying(false);
    }
    setOnline(true);
  };
  useEffect(() => {
    if (pendingImport && drawer === "files") confirmImport.current?.focus();
  }, [pendingImport, drawer]);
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
    // Reproduzir avança pelos eventos já recebidos, sem executar a operação de novo.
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
  // Centraliza carregamento, mensagens de erro e atualização da tela a partir da API.
  async function run(path: string, body?: unknown, onError: (message: string) => void = setError) {
    setBusy(true);
    setError("");
    setNotice("");
    try {
      const data = await api(path, body);
      consume(data);
      if (["import", "operation", "promote", "restore", "state"].includes(path))
        clearBatch();
      if (path === "state") {
        setCursor(0);
        setPlaying(false);
        setSnapshot(data.trace?.result ? "result" : "source1");
        setSlot((current) => data.state.slots[current] ? current : "AF1");
        setSecond((current) => current && data.state.slots[current] ? current : "");
      }
      return data;
    } catch (e) {
      setOnline(!(e instanceof MotorConnectionError));
      onError((e as Error).message);
      return null;
    } finally {
      setBusy(false);
    }
  }
  // Abre ou fecha um painel e guarda o botão que deve recuperar o foco.
  function toggle(panel: Drawer, e?: React.MouseEvent<HTMLButtonElement>) {
    if (e) actionRef.current = e.currentTarget;
    setDrawer(drawer === panel ? null : panel);
  }
  function clearBatch() {
    setBatch(null);
    setDetail((current) => current === "batch" ? "states" : current);
  }

  // Volta à vista do autômato quando o usuário escolhe outro espaço.
  function chooseSlot(next: Slot) {
    setSlot(next);
    setMode("automaton");
    setPlaying(false);
    clearBatch();
  }
  // Lê a entrada confirmada e deixa o motor validar o formato e substituir a sessão.
  async function importText(input: { name: string; data: File | string }) {
    setImportError("");
    setBusy(true);
    let contents: string;
    try {
      contents = typeof input.data === "string" ? input.data : await readUtf8(input.data);
    } catch (e) {
      setImportError((e as Error).message);
      setBusy(false);
      return;
    }
    const data = await run("import", contents, setImportError);
    if (data) {
      setSlot("AF1");
      setSecond("");
      setMode("automaton");
      setPlaying(false);
      setCursor(0);
      setDrawer(null);
      setPendingImport(null);
      setPasteMode(false);
      setJsonDraft("");
      setExportFeedback(null);
      setNotice(`${data.state.slots.AF2 ? "Dois autômatos importados" : "Autômato importado"} · ${input.name}`);
    }
  }
  // Faz as verificações de tamanho e extensão usadas pela seleção de arquivo e prepara a prévia.
  function prepareFile(files: FileList | null) {
    if (busy || !files?.length) return;
    setImportError("");
    setPendingImport(null);
    setPasteMode(false);
    if (files.length !== 1) {
      setImportError("Selecione um arquivo JSON por vez.");
      return;
    }
    const file = files[0];
    if (!/\.json$/i.test(file.name)) {
      setImportError("Selecione um arquivo com extensão .json.");
      return;
    }
    if (state && file.size > state.limits.bodyBytes) {
      setImportError(`O arquivo excede o limite de ${state.limits.bodyBytes / 1024 ** 2} MiB.`);
      return;
    }
    setPendingImport({ name: file.name, data: file });
  }
  // Pede a decisão ao motor e inicia a reprodução do rastro recebido.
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
  // Executa a operação escolhida e abre o rastro na vista do Resultado.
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
      setNotice("Novo autômato na aba Resultado.");
    }
  }
  // Envia o texto completo do TXT e mostra as decisões por linha no painel de detalhes.
  async function testFile(file?: File) {
    if (!file) return;
    if (state && file.size > state.limits.bodyBytes) {
      setError("O arquivo excede o limite de 2 MiB.");
      return;
    }
    setBusy(true);
    try {
      const content = await readUtf8(file);
      const payload = JSON.stringify({ source: slot, content });
      if (state && new TextEncoder().encode(payload).length > state.limits.bodyBytes) {
        throw new Error("O conteúdo excede 2 MiB ao ser enviado como JSON. Divida o TXT em arquivos menores.");
      }
      const data = await run("file-test", payload);
      if (data?.result) {
        setBatch(data.result);
        setBatchSource(slot);
        setDetail("batch");
        setDrawer("inspect");
      }
    } catch (e) {
      setError((e as Error).message);
      setBusy(false);
    }
  }
  // Transforma o JSON retornado pelo motor em download e libera a URL temporária.
  async function download(source: Slot, fromDrawer = false) {
    setExportFeedback(null);
    const data = await run("export", { sources: [source] }, (text) => {
      if (fromDrawer) setExportFeedback({ text, failed: true });
      else setError(text);
    });
    const file = data?.result?.files?.[0];
    if (!file) return;
    const url = URL.createObjectURL(new Blob([file.content], { type: "application/json" }));
    const link = document.createElement("a");
    link.href = url;
    link.download = source === "RESULT" ? "resultado.json" : file.name;
    link.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
    const text = `Download iniciado: ${link.download}`;
    if (fromDrawer) setExportFeedback({ text });
    else setNotice(text);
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
            aria-expanded={drawer === "files"}
            onClick={(e) => toggle("files", e)}
          >
            <Icon name="files" />
            Arquivos
          </button>
          <button
            className={drawer === "operations" ? "selected" : ""}
            aria-expanded={drawer === "operations"}
            onClick={(e) => toggle("operations", e)}
          >
            <Icon name="operations" />
            Operações
          </button>
          <button
            className={drawer === "inspect" ? "selected" : ""}
            aria-expanded={drawer === "inspect"}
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
          <button
            className="drawer-backdrop"
            aria-label="Fechar painel lateral"
            tabIndex={-1}
            onClick={() => {
              setDrawer(null);
              actionRef.current?.focus();
            }}
          />
        )}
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
                    Importar JSON
                    <Info label="Importar autômatos">
                      O JSON deve conter automato1; automato2 é opcional. Cada autômato pode ter sua própria descricao (ao final do objeto). A ordem das chaves é livre.
                    </Info>
                  </h3>
                  <button
                    ref={uploadButton}
                    className={`upload-area ${dragging ? "is-dragging" : ""}`}
                    disabled={busy}
                    onClick={() => upload.current?.click()}
                    onDragOver={(e) => {
                      if (!e.dataTransfer.types.includes("Files")) return;
                      e.preventDefault();
                      e.dataTransfer.dropEffect = "copy";
                      setDragging(true);
                    }}
                    onDragLeave={() => setDragging(false)}
                    onDrop={(e) => {
                      e.preventDefault();
                      setDragging(false);
                      prepareFile(e.dataTransfer.files);
                    }}
                  >
                    <span className="upload-icon"><Icon name="upload" /></span>
                    <span>
                      <strong>Escolher arquivo .json</strong>
                      <small>ou solte o arquivo aqui</small>
                    </span>
                  </button>
                  <input
                    hidden
                    ref={upload}
                    type="file"
                    accept=".json,application/json"
                    onChange={(e) => {
                      prepareFile(e.target.files);
                      e.target.value = "";
                    }}
                  />
                  <button
                    className="paste-toggle"
                    aria-expanded={pasteMode}
                    disabled={busy}
                    onClick={() => {
                      setPasteMode(!pasteMode);
                      setPendingImport(null);
                      setImportError("");
                    }}
                  >
                    <Icon name="paste" />
                    {pasteMode ? "Fechar editor JSON" : "Colar JSON"}
                  </button>
                  {(pasteMode || pendingImport) && (
                    <div className="import-preview">
                      {pasteMode ? (
                        <textarea
                          autoFocus
                          aria-label="Conteúdo JSON"
                          placeholder={'{ "automato1": { … } }'}
                          spellCheck={false}
                          value={jsonDraft}
                          disabled={busy}
                          onChange={(e) => {
                            setJsonDraft(e.target.value);
                            setImportError("");
                          }}
                        />
                      ) : pendingImport && (
                        <div className="pending-file">
                          <Icon name="file" />
                          <strong title={pendingImport.name}>{pendingImport.name}</strong>
                          <button
                            aria-label="Remover seleção"
                            disabled={busy}
                            onClick={() => {
                              setPendingImport(null);
                              setImportError("");
                              uploadButton.current?.focus();
                            }}
                          ><Icon name="close" /></button>
                        </div>
                      )}
                      {loadedSlots.length > 0 && (
                        <p className="import-hint">A importação substitui os autômatos da sessão.</p>
                      )}
                      <button
                        ref={confirmImport}
                        className="primary full"
                        disabled={busy || (pasteMode && !jsonDraft.trim())}
                        onClick={() =>
                          void importText(pendingImport ?? { name: "JSON colado", data: jsonDraft })
                        }
                      >
                        {busy ? "Importando…" : "Importar"}
                      </button>
                    </div>
                  )}
                  {importError && <p className="file-feedback failed" role="alert">{importError}</p>}
                  {loadedSlots.some((id) => state?.slots[id]?.definition.descricao !== undefined) && (
                    <details className="file-description">
                      <summary>Descrições dos autômatos</summary>
                      {loadedSlots.map((id) => {
                        const text = state?.slots[id]?.definition.descricao;
                        return text === undefined ? null : (
                          <p key={id}>
                            <strong>{names[id]}:</strong> {text}
                          </p>
                        );
                      })}
                    </details>
                  )}

                  {loadedSlots.length > 0 && (
                    <>
                      <h3 className="heading-help">
                        Exportar JSON
                        <Info label="Exportar JSON">
                          Cada botão baixa um arquivo que pode ser importado novamente.
                        </Info>
                      </h3>
                      <div className="export-list">
                        {loadedSlots.map((id) => (
                          <button
                            key={id}
                            aria-label={`Baixar JSON de ${names[id]}`}
                            disabled={busy}
                            onClick={() => void download(id, true)}
                          >
                            <strong>{names[id]}</strong>
                            <small>{state?.slots[id]?.type}</small>
                            <Icon name="download" />
                          </button>
                        ))}
                      </div>
                      {exportFeedback && (
                        <p className={`file-feedback ${exportFeedback.failed ? "failed" : ""}`}
                          role={exportFeedback.failed ? "alert" : "status"}>
                          {exportFeedback.text}
                        </p>
                      )}
                    </>
                  )}
                  <h3>Exemplos</h3>
                  <div className="example-list">
                    {examples.map((example, i) => (
                      <div className="example-row" key={i}>
                        <button
                          disabled={busy}
                          onClick={() => {
                            const input = { name: example.title, data: example.data };
                            if (!loadedSlots.length) {
                              void importText(input);
                              return;
                            }
                            setPasteMode(false);
                            setImportError("");
                            setPendingImport(input);
                          }}
                        >
                          {example.title}
                          <span><Icon name="arrow" /></span>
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
                                binaryOperations.includes(id) && state?.slots.AF2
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
                      {shown.definition.descricao && (
                        <p className="muted">{shown.definition.descricao}</p>
                      )}
                      <p className="muted">
                        Σ = {alphabetText(shown.definition.alfabeto)} ·{" "}
                        {shown.nodes.length} estados ·{" "}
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
                        Total {batch.total} · Aceitas {batch.accepted} ·{" "}
                        Rejeitadas {batch.rejected} · Inválidas {batch.invalid}
                      </p>
                      <div className="batch-list">
                        {batch.rows.map((row) => !row.valid ? (
                          <details key={row.line}>
                            <summary className="batch-row">
                              <code>{row.line}</code>
                              <strong>{JSON.stringify(row.word)}</strong>
                              <span className="invalid">Inválida</span>
                            </summary>
                            <p className="batch-error">{row.error?.message}</p>
                          </details>
                        ) : (
                          <button
                            key={row.line}
                            className="batch-row"
                            disabled={busy}
                            onClick={() => {
                              setWord(row.word);
                              void testWord(row.word, batchSource);
                            }}
                          >
                            <code>{row.line}</code>
                            <strong>{row.word || "λ"}</strong>
                            <span className={row.accepted ? "accepted" : "rejected"}>
                              {row.accepted ? "Aceita" : "Rejeitada"}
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
              aria-label={`Baixar JSON de ${names[slot]}`}
              title={`Baixar JSON de ${names[slot]}`}
              disabled={busy || !state?.slots[slot]}
              onClick={() => void download(slot)}
            >
              <Icon name="download" />
              <span>Baixar JSON</span>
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
                  onClick={(e) => {
                    actionRef.current = e.currentTarget;
                    if (drawer === "files") uploadButton.current?.focus();
                    else setDrawer("files");
                  }}
                >
                  <Icon name="upload" />
                  Importar JSON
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
              <span>Testar .txt</span>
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
            ? `Σ = ${alphabetText(shown.definition.alfabeto)}`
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
