import { useEffect, useId, useRef, useState } from "react";
import { createPortal } from "react-dom";

/** Ajuda opcional: funciona com mouse, toque e teclado, fora do recorte da gaveta. */
export function Info({
  label,
  children,
}: {
  label: string;
  children: React.ReactNode;
}) {
  const id = useId(),
    button = useRef<HTMLButtonElement>(null),
    panel = useRef<HTMLDivElement>(null);
  const timer = useRef<ReturnType<typeof setTimeout> | null>(null);
  const [position, setPosition] = useState({ left: 0, top: 0 }),
    [open, setOpen] = useState(false);
  // Posiciona a ajuda perto do botão e a desloca para cima se faltar espaço abaixo.
  function show() {
    if (timer.current) clearTimeout(timer.current);
    const r = button.current?.getBoundingClientRect();
    if (r)
      setPosition({
        left: Math.max(12, Math.min(r.left, window.innerWidth - 282)),
        top:
          r.bottom + 150 > window.innerHeight
            ? Math.max(12, r.top - 140)
            : r.bottom + 9,
      });
    setOpen(true);
  }
  function leave() {
    // Dá tempo de mover o ponteiro do ícone até a própria caixa de ajuda.
    timer.current = setTimeout(() => setOpen(false), 180);
  }
  useEffect(() => {
    if (!open) return;
    const outside = (e: PointerEvent) => {
      if (
        !button.current?.contains(e.target as Node) &&
        !panel.current?.contains(e.target as Node)
      )
        setOpen(false);
    };
    const escape = (e: KeyboardEvent) => {
      if (e.key === "Escape") {
        e.preventDefault();
        e.stopImmediatePropagation();
        setOpen(false);
      }
    };
    document.addEventListener("pointerdown", outside);
    window.addEventListener("keydown", escape, true);
    return () => {
      document.removeEventListener("pointerdown", outside);
      window.removeEventListener("keydown", escape, true);
    };
  }, [open]);
  useEffect(
    () => () => {
      if (timer.current) clearTimeout(timer.current);
    },
    [],
  );
  return (
    <>
      <button
        ref={button}
        type="button"
        className="info-button"
        aria-label={`Ajuda: ${label}`}
        aria-describedby={open ? id : undefined}
        onMouseEnter={show}
        onMouseLeave={leave}
        onFocus={show}
        onBlur={leave}
        onClick={show}
      >
        <svg
          width="16"
          height="16"
          viewBox="0 0 24 24"
          fill="none"
          stroke="currentColor"
          strokeWidth="1.6"
          aria-hidden="true"
        >
          <circle cx="12" cy="12" r="9" />
          <path d="M12 11v6" />
          <circle cx="12" cy="7.5" r=".6" fill="currentColor" />
        </svg>
      </button>
      {open &&
        createPortal(
          <div
            ref={panel}
            id={id}
            role="tooltip"
            className="info-popover"
            style={position}
            onMouseEnter={() => {
              if (timer.current) clearTimeout(timer.current);
            }}
            onMouseLeave={leave}
          >
            {children}
          </div>,
          document.body,
        )}
    </>
  );
}
