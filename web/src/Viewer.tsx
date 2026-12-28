import { useEffect, useEffectEvent, useRef, useState } from "react";
import type { Manual } from "./api";
import { finished, momentOf } from "./movement";
import { FurnitureView } from "./view3d";

interface Props {
  manual: Exclude<Manual, { scene: null }>;
  /** Changes with the design, but not with its sizes. */
  design: string;
  /** The step to show, or null for the finished furniture. */
  step: number | null;
  /** Changes when the movement should be shown again. */
  replay: number;
}

const DURATION = 2600;

export function Viewer({ manual, design, step, replay }: Props) {
  const host = useRef<HTMLDivElement>(null);
  const [view, setView] = useState<FurnitureView | null>(null);
  const [failed, setFailed] = useState(false);
  const framed = useRef("");

  const start = useEffectEvent((element: HTMLDivElement) => {
    try {
      const created = new FurnitureView(element);
      setView(created);
      return created;
    } catch {
      setFailed(true);
      return null;
    }
  });
  useEffect(() => {
    if (!host.current) return;
    const created = start(host.current);
    return () => created?.dispose();
  }, []);

  useEffect(() => {
    if (!view) return;
    view.setScene(manual.scene, manual.plan.locked, framed.current !== design);
    framed.current = design;
  }, [view, manual, design]);

  useEffect(() => {
    if (!view) return;
    if (step === null || manual.status !== "found") {
      view.show(finished(manual.scene));
      return;
    }
    let request = 0;
    const still = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
    if (still) {
      view.show(momentOf(manual.scene, manual.plan, step, 1));
      return;
    }
    let began: number | null = null;
    const move = (now: number) => {
      began ??= now;
      const time = Math.min(1, (now - began) / DURATION);
      view.show(momentOf(manual.scene, manual.plan, step, time));
      if (time < 1) request = requestAnimationFrame(move);
    };
    request = requestAnimationFrame(move);
    return () => cancelAnimationFrame(request);
  }, [view, manual, step, replay]);

  return (
    <div className="viewer" ref={host} data-testid="viewer">
      {failed ? (
        <p className="viewer-note">This browser cannot show 3D. The manual still works.</p>
      ) : (
        <button type="button" className="viewer-reset" onClick={() => view?.resetCamera()}>
          Reset view
        </button>
      )}
    </div>
  );
}
