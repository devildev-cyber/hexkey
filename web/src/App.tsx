import { useEffect, useState } from "react";
import type { Sample, Settings } from "./api";
import { listSamples, loadSample, makePdf } from "./api";
import { ManualPages } from "./ManualPages";
import { SizeControl } from "./SizeControl";
import { Status } from "./Status";
import type { Request } from "./useManual";
import { useManual } from "./useManual";
import { Viewer } from "./Viewer";

/** Pages before the first step: the cover and the parts list. */
const FRONT_PAGES = 2;
const NO_SETTINGS: Settings = {};

const messageOf = (error: unknown) => (error instanceof Error ? error.message : String(error));

export function App() {
  const [samples, setSamples] = useState<Sample[]>([]);
  const [chosen, setChosen] = useState("");
  const [request, setRequest] = useState<Request | null>(null);
  /** 0 is the cover, 1 the parts list, and from 2 on come the steps. */
  const [place, setPlace] = useState(0);
  const [replay, setReplay] = useState(0);
  const [failure, setFailure] = useState<string | null>(null);
  const { manual, scene, error, isWorking, isCurrent } = useManual(request);

  const open = (design: string, name: string) => {
    setChosen(name);
    setFailure(null);
    setPlace(0);
    setRequest({ design, settings: NO_SETTINGS });
  };

  const openSample = (id: string) =>
    loadSample(id).then(
      (design) => open(design, id),
      (reason: unknown) => setFailure(messageOf(reason)),
    );

  useEffect(() => {
    let isGone = false;
    const start = async () => {
      const list = await listSamples();
      const first = list[0];
      if (isGone || !first) return;
      const design = await loadSample(first.id);
      if (isGone) return;
      setSamples(list);
      setChosen(first.id);
      setRequest({ design, settings: NO_SETTINGS });
    };
    start().catch((reason: unknown) => setFailure(messageOf(reason)));
    return () => {
      isGone = true;
    };
  }, []);

  const openFile = async (file: File) => {
    if (file.size > 1_000_000) {
      setFailure("A design file cannot be larger than 1 MB.");
      return;
    }
    open(await file.text(), "file");
  };

  const parameters = scene?.parameters ?? [];
  const pages = manual?.pages ?? null;
  const steps = manual?.status === "found" ? manual.plan.steps.length : 0;
  const last = steps + FRONT_PAGES - 1;
  const at = pages ? Math.min(place, last) : 0;
  const step = at >= FRONT_PAGES ? at - FRONT_PAGES : null;
  const page = step === null ? at : FRONT_PAGES + Math.floor(step / 2);
  const canPrint = isCurrent && pages !== null;

  const change = (id: string, value: number) => {
    if (!request) return;
    // Sizes that were never touched keep following the design file.
    setRequest({ ...request, settings: { ...request.settings, [id]: value } });
  };

  const download = async () => {
    if (!request || !scene) return;
    try {
      const address = URL.createObjectURL(await makePdf(request.design, request.settings));
      const link = document.createElement("a");
      link.href = address;
      link.download = `${scene.name}.pdf`;
      link.click();
      setTimeout(() => URL.revokeObjectURL(address), 60_000);
    } catch (reason) {
      setFailure(messageOf(reason));
    }
  };

  return (
    <div className="app">
      <header>
        <img src="/icon.svg" alt="" width="26" height="26" />
        <h1>Hexkey</h1>
        <label className="choose">
          Design
          <select value={chosen} onChange={(event) => void openSample(event.target.value)}>
            {chosen === "file" && <option value="file">{scene?.name ?? "Your file"}</option>}
            {samples.map((sample) => (
              <option key={sample.id} value={sample.id}>
                {sample.name}
              </option>
            ))}
          </select>
        </label>
        <label className="button">
          Open a file
          <input
            type="file"
            accept=".json,application/json"
            onChange={(event) => {
              const file = event.target.files?.[0];
              event.target.value = "";
              if (file) void openFile(file);
            }}
          />
        </label>
        <span className="space" />
        <button type="button" disabled={!canPrint} onClick={() => void download()}>
          Download PDF
        </button>
        <button type="button" className="main" disabled={!canPrint} onClick={() => window.print()}>
          Print
        </button>
      </header>

      {(failure ?? error) && (
        <p className="failure" role="alert">
          {failure ?? error}
        </p>
      )}

      <main aria-busy={isWorking} className={pages ? "" : "no-pages"}>
        <aside>
          {scene && (
            <section>
              <h2>{scene.name}</h2>
              <p>{scene.description}</p>
            </section>
          )}
          {request && parameters.length > 0 && (
            <section aria-label="Sizes">
              {parameters.map((parameter) => (
                <SizeControl
                  key={parameter.id}
                  parameter={parameter}
                  value={request.settings[parameter.id] ?? parameter.value}
                  onChange={(value) => change(parameter.id, value)}
                />
              ))}
            </section>
          )}
          {isWorking ? (
            <div className="status working" role="status">
              <h2>Working out the manual…</h2>
            </div>
          ) : (
            manual && isCurrent && <Status manual={manual} />
          )}
        </aside>

        <section className="stage" aria-label="Furniture">
          {manual?.scene && (
            <Viewer manual={manual} design={request?.design ?? ""} step={step} replay={replay} />
          )}
        </section>

        {pages && (
          <section className={isCurrent ? "paper" : "paper old"} aria-label="Manual">
            <ManualPages pages={pages} current={page} />
          </section>
        )}
      </main>

      {pages && (
        <nav aria-label="Steps">
          <button type="button" disabled={at === 0} onClick={() => setPlace(at - 1)}>
            Back
          </button>
          <ol>
            {Array.from({ length: last + 1 }, (_, index) => (
              <li key={index}>
                <button
                  type="button"
                  aria-current={index === at ? "step" : undefined}
                  onClick={() => {
                    setPlace(index);
                    if (index === at) setReplay(replay + 1);
                  }}
                >
                  {index === 0 ? "Cover" : index === 1 ? "Parts" : index - 1}
                </button>
              </li>
            ))}
          </ol>
          <button
            type="button"
            disabled={step === null}
            onClick={() => setReplay((count) => count + 1)}
          >
            Show again
          </button>
          <button type="button" disabled={at === last} onClick={() => setPlace(at + 1)}>
            Next
          </button>
        </nav>
      )}
    </div>
  );
}
