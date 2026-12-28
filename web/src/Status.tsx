import type { Manual } from "./api";

const SIDES = { left: "left", right: "right", front: "front", back: "back" } as const;

function sideText(side: string): string {
  return side in SIDES ? `from the ${side}` : `from ${side}`;
}

export function Status({ manual }: { manual: Manual }) {
  if (manual.status === "bad-design") {
    return (
      <div className="status bad" role="status">
        <h2>This design has a problem</h2>
        <ul>
          {manual.problems.map((problem) => (
            <li key={problem}>{problem}</li>
          ))}
        </ul>
      </div>
    );
  }
  const { plan, scene } = manual;
  if (manual.status === "rejected") {
    return (
      <div className="status bad" role="status">
        <h2>No manual: the check failed</h2>
        <p>
          The planner found an order, but the separate checker does not accept it. This is a mistake
          in Hexkey, not in the design.
        </p>
        <ul>
          {manual.problems.map((problem) => (
            <li key={problem}>{problem}</li>
          ))}
        </ul>
      </div>
    );
  }
  if (manual.status === "gave-up") {
    return (
      <div className="status unsure" role="status">
        <h2>No answer yet</h2>
        <p>{plan.message}</p>
      </div>
    );
  }
  const names = new Map([...scene.panels, ...scene.hardware].map((item) => [item.id, item.name]));
  if (manual.status === "impossible") {
    return (
      <div className="status bad" role="status">
        <h2>This cannot be assembled</h2>
        <p>
          No order works when parts are added one at a time in straight lines.
          {plan.locked.length > 0 && " The orange parts lock each other:"}
        </p>
        {plan.locked.map((id) => (
          <details key={id}>
            <summary>{names.get(id)}</summary>
            <ul>
              {plan.obstacles
                .filter((obstacle) => obstacle.panel === id)
                .map((obstacle) => (
                  <li key={obstacle.from}>
                    {sideText(obstacle.from)}: stopped by{" "}
                    {[...new Set(obstacle.blocked_by.map((item) => names.get(item)))].join("; ")}
                  </li>
                ))}
            </ul>
          </details>
        ))}
      </div>
    );
  }
  return (
    <div className="status good" role="status">
      <h2>It can be assembled</h2>
      <p>A separate program replayed all {plan.steps.length} steps and found no collision.</p>
      <p>{plan.message}</p>
    </div>
  );
}
