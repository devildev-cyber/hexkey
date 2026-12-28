import { useState } from "react";
import type { Parameter } from "./api";
import { fromMillimetres, inMillimetres } from "./sizes";

interface Props {
  parameter: Parameter;
  value: number;
  onChange: (value: number) => void;
}

export function SizeControl({ parameter, value, onChange }: Props) {
  // What is being typed, until it is finished with Enter or by leaving the field.
  const [typed, setTyped] = useState<string | null>(null);
  const { id, label, min, max, step } = parameter;

  const finish = () => {
    if (typed === null) return;
    const size = fromMillimetres(typed, parameter);
    if (size !== null) onChange(size);
    setTyped(null);
  };

  return (
    <div className="size">
      <label htmlFor={`size-${id}`}>{label}</label>
      <span className="size-field">
        <input
          id={`size-${id}`}
          type="text"
          inputMode="decimal"
          value={typed ?? inMillimetres(value)}
          onChange={(event) => setTyped(event.target.value)}
          onBlur={finish}
          onKeyDown={(event) => {
            if (event.key === "Enter") finish();
            if (event.key === "Escape") setTyped(null);
          }}
        />
        mm
      </span>
      <input
        type="range"
        aria-label={`${label} slider`}
        min={min}
        max={max}
        step={step}
        value={value}
        onChange={(event) => onChange(Number(event.target.value))}
      />
      <span className="size-range">
        {inMillimetres(min)} to {inMillimetres(max)} mm
      </span>
    </div>
  );
}
