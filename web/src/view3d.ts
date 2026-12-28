import * as THREE from "three";
import { OrbitControls } from "three/addons/controls/OrbitControls.js";
import type { Hardware, Panel, Scene } from "./api";
import type { Moment, Vector } from "./movement";
import { shiftTowards } from "./movement";

const COLORS = {
  placed: { face: 0xf6efe0, edge: 0x6b675f },
  new: { face: 0x8cc4e4, edge: 0x0c344a },
  locked: { face: 0xf2b38a, edge: 0x7a2e0a },
  hardware: { face: 0x9a9a9e, edge: 0x55555a },
};
type Look = keyof typeof COLORS;

interface Item {
  /** Moves during a step. */
  group: THREE.Group;
  /** Stands inside the group and holds the shape, in the furniture's own positions. */
  shape: THREE.Group;
  isHardware: boolean;
  faces: THREE.Mesh[];
  lines: THREE.LineSegments[];
}

/** Draws furniture with Three.js. One unit in the scene is one tenth of a millimetre. */
export class FurnitureView {
  /** Changes when a new picture has been drawn. */
  frames = 0;
  private readonly renderer: THREE.WebGLRenderer;
  private readonly scene3d = new THREE.Scene();
  private readonly camera = new THREE.PerspectiveCamera(32, 1, 10, 1_000_000);
  private readonly controls: OrbitControls;
  private readonly observer: ResizeObserver;
  private readonly materials: Record<Look, [THREE.Material, THREE.Material]>;
  /** Stands on the floor. The furniture inside it can be turned over. */
  private readonly build = new THREE.Group();
  private readonly items = new Map<string, Item>();
  private size: Vector = [1, 1, 1];
  private locked = new Set<string>();
  private request = 0;

  constructor(private readonly host: HTMLElement) {
    this.renderer = new THREE.WebGLRenderer({ antialias: true });
    this.renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
    this.scene3d.background = new THREE.Color(0xf6f7f8);
    this.camera.up.set(0, 0, 1);
    this.controls = new OrbitControls(this.camera, this.renderer.domElement);
    this.controls.addEventListener("change", this.draw);

    this.scene3d.add(new THREE.HemisphereLight(0xffffff, 0xd4d6da, 2.9));
    const lamp = new THREE.DirectionalLight(0xffffff, 1.3);
    lamp.position.set(-0.4, -1, 1.3);
    this.scene3d.add(lamp, this.build);

    this.materials = {
      placed: materialsOf("placed"),
      new: materialsOf("new"),
      locked: materialsOf("locked"),
      hardware: materialsOf("hardware"),
    };

    host.append(this.renderer.domElement);
    this.resize();
    this.observer = new ResizeObserver(this.resize);
    this.observer.observe(host);
  }

  /** Show other furniture. The camera only moves when asked to. */
  setScene(scene: Scene, locked: readonly string[], moveCamera: boolean) {
    this.clear();
    this.locked = new Set(locked);
    const bounds = new THREE.Box3();
    for (const panel of scene.panels) {
      for (const [x0, y0, z0, x1, y1, z1] of panel.boxes) {
        bounds.expandByPoint(new THREE.Vector3(x0, y0, z0));
        bounds.expandByPoint(new THREE.Vector3(x1, y1, z1));
      }
      this.add(panel.id, panelItem(panel));
    }
    for (const piece of scene.hardware) this.add(piece.id, hardwareItem(piece));
    // Turning over happens around the middle of the furniture.
    const middle = bounds.getCenter(new THREE.Vector3());
    for (const item of this.items.values()) item.shape.position.copy(middle).negate();
    this.size = bounds.getSize(new THREE.Vector3()).toArray();
    if (moveCamera) this.resetCamera();
  }

  resetCamera() {
    const [width, depth, height] = this.size;
    const radius = Math.hypot(width, depth, height) / 2;
    // The view may be narrower than high. A little room is left for parts that arrive.
    const upwards = Math.tan((this.camera.fov / 2) * (Math.PI / 180));
    const angle = Math.atan(upwards * Math.min(1, this.camera.aspect));
    const away = (radius / Math.sin(angle)) * 1.15;
    const direction = new THREE.Vector3(0.5, -0.8, 0.42).normalize();
    this.controls.target.set(0, 0, height / 2);
    this.camera.position.copy(direction.multiplyScalar(away)).add(this.controls.target);
    this.camera.near = away / 100;
    this.camera.far = away * 20;
    this.camera.updateProjectionMatrix();
    this.controls.update();
    this.draw();
  }

  show(moment: Moment) {
    const shown = new Set<string>();
    for (const { id, isNew, shift } of moment.items) {
      const item = this.items.get(id);
      if (!item) continue;
      shown.add(id);
      item.group.position.set(...shift);
      const look: Look = this.locked.has(id)
        ? "locked"
        : isNew
          ? "new"
          : item.isHardware
            ? "hardware"
            : "placed";
      const [face, edge] = this.materials[look];
      for (const mesh of item.faces) mesh.material = face;
      for (const line of item.lines) line.material = edge;
    }
    for (const [id, item] of this.items) item.group.visible = shown.has(id);

    // Turn around the middle from front to back, and keep the lowest edge on the floor.
    const [, depth, height] = this.size;
    const angle = moment.turned * Math.PI;
    const half = (Math.abs(Math.cos(angle)) * height + Math.abs(Math.sin(angle)) * depth) / 2;
    this.build.rotation.set(-angle, 0, 0);
    this.build.position.set(0, 0, half);
    this.draw();
  }

  dispose() {
    cancelAnimationFrame(this.request);
    this.observer.disconnect();
    this.controls.dispose();
    this.clear();
    for (const [face, edge] of Object.values(this.materials)) {
      face.dispose();
      edge.dispose();
    }
    this.renderer.dispose();
    this.renderer.domElement.remove();
  }

  private add(id: string, item: Item) {
    this.items.set(id, item);
    this.build.add(item.group);
  }

  private clear() {
    for (const item of this.items.values()) {
      this.build.remove(item.group);
      for (const part of [...item.faces, ...item.lines]) part.geometry.dispose();
    }
    this.items.clear();
  }

  private readonly resize = () => {
    const { clientWidth, clientHeight } = this.host;
    if (clientWidth === 0 || clientHeight === 0) return;
    this.renderer.setSize(clientWidth, clientHeight);
    this.camera.aspect = clientWidth / clientHeight;
    this.camera.updateProjectionMatrix();
    this.draw();
  };

  /** Draw once before the next picture, however often this is called. */
  private readonly draw = () => {
    if (this.request !== 0) return;
    this.request = requestAnimationFrame(() => {
      this.request = 0;
      this.renderer.render(this.scene3d, this.camera);
      this.frames += 1;
      this.renderer.domElement.dataset["frames"] = String(this.frames);
    });
  };
}

function materialsOf(look: Look): [THREE.Material, THREE.Material] {
  const { face, edge } = COLORS[look];
  return [
    // Faces step back a little, so that the edges on them stay visible.
    new THREE.MeshLambertMaterial({
      color: face,
      polygonOffset: true,
      polygonOffsetFactor: 1,
      polygonOffsetUnits: 1,
    }),
    new THREE.LineBasicMaterial({ color: edge }),
  ];
}

function itemOf(faces: THREE.Mesh[], lines: THREE.LineSegments[], isHardware: boolean): Item {
  const group = new THREE.Group();
  const shape = new THREE.Group();
  shape.add(...faces, ...lines);
  group.add(shape);
  return { group, shape, faces, lines, isHardware };
}

function panelItem(panel: Panel): Item {
  const faces = panel.boxes.map(([x0, y0, z0, x1, y1, z1]) => {
    const mesh = new THREE.Mesh(new THREE.BoxGeometry(x1 - x0, y1 - y0, z1 - z0));
    mesh.position.set((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
    return mesh;
  });
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", new THREE.Float32BufferAttribute(panel.edges.flat(), 3));
  return itemOf(faces, [new THREE.LineSegments(geometry)], false);
}

function hardwareItem(piece: Hardware): Item {
  const faces: THREE.Mesh[] = [];
  const outwards = new THREE.Vector3(...shiftTowards(piece.from, 1));
  const cylinder = (at: THREE.Vector3, diameter: number, length: number) => {
    const mesh = new THREE.Mesh(new THREE.CylinderGeometry(diameter / 2, diameter / 2, length, 20));
    mesh.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), outwards);
    mesh.position.copy(at);
    faces.push(mesh);
  };
  for (const point of piece.at) {
    const at = new THREE.Vector3(...point);
    if (piece.type === "dowel") {
      cylinder(at, piece.diameter, piece.length);
      continue;
    }
    const head = piece.head_height ?? 0;
    const inside = (depth: number) => at.clone().addScaledVector(outwards, -depth);
    // The head stands out by a hair, or it would flicker in the surface that it is level with.
    cylinder(inside(head / 2 - 2), piece.head_diameter ?? piece.diameter, head);
    cylinder(inside((head + piece.length) / 2), piece.diameter, piece.length - head);
  }
  return itemOf(faces, [], true);
}
