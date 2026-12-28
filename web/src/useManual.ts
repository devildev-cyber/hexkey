import { useEffect, useState } from "react";
import type { Manual, Scene, Settings } from "./api";
import { makeManual } from "./api";

export interface Request {
  design: string;
  settings: Settings;
}

type Answer = { request: Request } & ({ manual: Manual } | { error: string });

const WAIT = 250;

/**
 * The manual for a design with these sizes. While a new one is being made, `manual` is still the
 * last one of this design and `isCurrent` is false: it must not be printed for the new sizes.
 */
export function useManual(request: Request | null) {
  const [answer, setAnswer] = useState<Answer | null>(null);
  /** The last good answers, for showing something while waiting and for the names of the sizes. */
  const [last, setLast] = useState<{ design: string; manual: Manual; scene: Scene | null }>();

  useEffect(() => {
    if (!request) return;
    const { design, settings } = request;
    const controller = new AbortController();
    const timer = setTimeout(() => {
      makeManual(design, settings, controller.signal).then(
        (manual) => {
          if (controller.signal.aborted) return;
          setAnswer({ request, manual });
          setLast((before) => ({
            design,
            manual,
            scene: manual.scene ?? (before?.design === design ? before.scene : null),
          }));
        },
        (error: unknown) => {
          if (controller.signal.aborted) return;
          setAnswer({ request, error: error instanceof Error ? error.message : String(error) });
        },
      );
    }, WAIT);
    return () => {
      clearTimeout(timer);
      controller.abort();
    };
  }, [request]);

  const isAnswered = answer !== null && answer.request === request;
  const known = last && last.design === request?.design ? last : null;
  return {
    manual: known?.manual ?? null,
    /** The furniture as it last was, also when the newest sizes are refused. */
    scene: known?.scene ?? null,
    error: isAnswered && "error" in answer ? answer.error : null,
    isWorking: request !== null && !isAnswered,
    isCurrent: isAnswered && "manual" in answer,
  };
}
