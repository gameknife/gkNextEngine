import * as THREE from "three";
import { GLTFLoader } from "three/addons/loaders/GLTFLoader.js";
import { MeshoptDecoder } from "three/addons/libs/meshopt_decoder.module.js";
import type { ActorAssets } from "./actors";
import { Assets, assetURL } from "./assets";
import type { Manifest } from "./types";

interface RigBone {
    name: string;
    parent: number;
    bindT: THREE.Vector3;
    bindR: THREE.Quaternion;
    bindS: THREE.Vector3;
}

interface Vec3Key { time: number; value: THREE.Vector3; }
interface QuatKey { time: number; value: THREE.Quaternion; }

interface RigChannel {
    bone: number;
    pos: Vec3Key[];
    rot: QuatKey[];
    scale: Vec3Key[];
}

interface RigClip {
    name: string;
    duration: number;
    loop: boolean;
    channels: RigChannel[];
}

interface ParsedRig {
    bones: RigBone[];
    clips: RigClip[];
}

// Parses NDR1 binary exported by NextDayzBake/BakeRig.cpp.
function parseRigBinary(data: Uint8Array): ParsedRig {
    const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
    const utf8 = new TextDecoder();
    let offset = 4; // skip "NDR1"
    const u32 = () => { const v = view.getUint32(offset, true); offset += 4; return v; };
    const i32 = () => { const v = view.getInt32(offset, true); offset += 4; return v; };
    const f32 = () => { const v = view.getFloat32(offset, true); offset += 4; return v; };
    const str = () => {
        const len = u32();
        const s = utf8.decode(data.subarray(offset, offset + len));
        offset += len;
        return s;
    };

    const boneCount = u32();
    const clipCount = u32();
    const bones: RigBone[] = [];
    for (let i = 0; i < boneCount; ++i) {
        const name = str();
        const parent = i32();
        const bindT = new THREE.Vector3(f32(), f32(), f32());
        const bindR = new THREE.Quaternion(f32(), f32(), f32(), f32()).normalize();
        const bindS = new THREE.Vector3(f32(), f32(), f32());
        bones.push({ name, parent, bindT, bindR, bindS });
    }

    const clips: RigClip[] = [];
    for (let c = 0; c < clipCount; ++c) {
        const name = str();
        const duration = f32();
        const loop = data[offset++] !== 0;
        const channelCount = u32();
        const channels: RigChannel[] = [];
        for (let ch = 0; ch < channelCount; ++ch) {
            const bone = i32();
            const posCount = u32();
            const pos: Vec3Key[] = [];
            for (let k = 0; k < posCount; ++k) pos.push({ time: f32(), value: new THREE.Vector3(f32(), f32(), f32()) });
            const rotCount = u32();
            const rot: QuatKey[] = [];
            for (let k = 0; k < rotCount; ++k) {
                rot.push({ time: f32(), value: new THREE.Quaternion(f32(), f32(), f32(), f32()).normalize() });
            }
            const scaleCount = u32();
            const scale: Vec3Key[] = [];
            for (let k = 0; k < scaleCount; ++k) scale.push({ time: f32(), value: new THREE.Vector3(f32(), f32(), f32()) });
            channels.push({ bone, pos, rot, scale });
        }
        clips.push({ name, duration, loop, channels });
    }
    return { bones, clips };
}

function sampleVec3(keys: Vec3Key[], t: number, out: THREE.Vector3) {
    if (keys.length === 1 || t <= keys[0].time) return out.copy(keys[0].value);
    const last = keys[keys.length - 1];
    if (t >= last.time) return out.copy(last.value);
    for (let i = 0; i + 1 < keys.length; ++i) {
        const a = keys[i], b = keys[i + 1];
        if (t >= a.time && t <= b.time) {
            const span = b.time - a.time;
            const alpha = span > 1e-6 ? (t - a.time) / span : 0;
            return out.lerpVectors(a.value, b.value, alpha);
        }
    }
    return out.copy(last.value);
}

function sampleQuat(keys: QuatKey[], t: number, out: THREE.Quaternion) {
    if (keys.length === 1 || t <= keys[0].time) return out.copy(keys[0].value);
    const last = keys[keys.length - 1];
    if (t >= last.time) return out.copy(last.value);
    for (let i = 0; i + 1 < keys.length; ++i) {
        const a = keys[i], b = keys[i + 1];
        if (t >= a.time && t <= b.time) {
            const span = b.time - a.time;
            const alpha = span > 1e-6 ? (t - a.time) / span : 0;
            return out.slerpQuaternions(a.value, b.value, alpha).normalize();
        }
    }
    return out.copy(last.value);
}

interface AttachedPart {
    bone: number;
    name: string;
    object: THREE.Object3D;
}

// Default starter wardrobe matching Desktop cabin survivor (boonie hat, field jacket, chest rig, tactical pants, small pack).
const DEFAULT_CABIN_WARDROBE = ["hat_boonie", "jacket", "vest_military", "pants_tactical", "backpack_small"];

// Exact Desktop Helicopter Cabin (baked from assets/scad/scenes/nextdayz_helicopter_lobby.scad)
// + live-dressed seated 3D Survivor animated by the exact "cabin_seated" clip from nextdayz_survivor.rig.bin.
export class LobbyScene {
    private renderer: THREE.WebGLRenderer;
    private scene = new THREE.Scene();
    // Exact Desktop "Cabin" gk_camera: SCAD [1.20, -1.50, 1.00] -> [-0.42, -0.28, 0.84], fov 40
    // Converted SCAD (x, y, z) -> Engine/Three Y-up (x, z, -y)
    private camera = new THREE.PerspectiveCamera(40, 16 / 9, 0.08, 60);
    private readonly baseCamPos = new THREE.Vector3(1.20, 1.00, 1.50);
    private readonly baseCamTarget = new THREE.Vector3(-0.42, 0.84, 0.28);

    private cabinGroup = new THREE.Group();
    private survivorRoot = new THREE.Group();
    private bodyParts: AttachedPart[] = [];
    private gearParts: AttachedPart[] = [];
    private rig: ParsedRig;
    private seatedClip: RigClip | null;
    private boneWorlds: THREE.Matrix4[] = [];
    private active = false;
    private rafId = 0;
    private elapsed = 0;
    private lastTime = 0;
    private panOffset = 0;
    private dragging = false;
    private dragX = 0;
    private gearKey = "";
    private resizeObserver: ResizeObserver;

    // Scratch math objects to avoid per-frame allocations
    private tmpT = new THREE.Vector3();
    private tmpR = new THREE.Quaternion();
    private tmpS = new THREE.Vector3();
    private tmpPos = new THREE.Vector3();
    private tmpRot = new THREE.Quaternion();
    private tmpScale = new THREE.Vector3();
    private tmpLocal = new THREE.Matrix4();

    constructor(private host: HTMLElement, private assets: ActorAssets, manifest: Manifest) {
        this.renderer = new THREE.WebGLRenderer({ antialias: true, alpha: false, powerPreference: "default" });
        this.renderer.outputColorSpace = THREE.SRGBColorSpace;
        this.renderer.toneMapping = THREE.ACESFilmicToneMapping;
        this.renderer.toneMappingExposure = 1.12;
        this.renderer.shadowMap.enabled = true;
        this.renderer.shadowMap.type = THREE.PCFShadowMap;
        this.renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 1.75));
        this.renderer.domElement.className = "lobby-canvas";
        host.replaceChildren(this.renderer.domElement);

        this.scene.background = new THREE.Color(0x111514);
        this.scene.add(this.cabinGroup);

        this.rig = parseRigBinary(assets.survivor.bytes);
        this.seatedClip = this.rig.clips.find(c => c.name === "cabin_seated")
            ?? this.rig.clips.find(c => c.name === "idle")
            ?? null;
        this.boneWorlds = this.rig.bones.map(() => new THREE.Matrix4());

        this.buildLights();
        this.buildPortWindowGlow();
        this.buildSurvivor();
        this.setLoadout([]);
        void this.loadCabinModel(manifest);

        this.camera.position.copy(this.baseCamPos);
        this.camera.lookAt(this.baseCamTarget);

        this.resizeObserver = new ResizeObserver(() => this.resize());
        this.resizeObserver.observe(host);
        this.resize();

        const dom = this.renderer.domElement;
        dom.addEventListener("pointerdown", e => {
            this.dragging = true;
            this.dragX = e.clientX;
        });
        window.addEventListener("pointermove", e => {
            if (!this.dragging || !this.active) return;
            this.panOffset = Math.max(-0.35, Math.min(0.35, this.panOffset + (e.clientX - this.dragX) * 0.0014));
            this.dragX = e.clientX;
        });
        window.addEventListener("pointerup", () => { this.dragging = false; });
    }

    private buildLights() {
        // Matches Desktop NextDayzGameInstance::cabinEnv_ & cabinLights_ portrait mood
        const hemi = new THREE.HemisphereLight(0x8cb8e0, 0x262822, 0.85);
        this.scene.add(hemi);

        // 1. Low warm sun key light coming through open starboard door (+X side)
        const sunKey = new THREE.DirectionalLight(0xffbd80, 2.35);
        sunKey.position.set(3.4, 1.75, 2.1);
        sunKey.target.position.set(-0.2, 0.85, -0.2);
        sunKey.castShadow = true;
        sunKey.shadow.mapSize.set(1024, 1024);
        sunKey.shadow.camera.near = 0.5;
        sunKey.shadow.camera.far = 10;
        sunKey.shadow.camera.left = -2.4;
        sunKey.shadow.camera.right = 2.4;
        sunKey.shadow.camera.top = 2.4;
        sunKey.shadow.camera.bottom = -1.2;
        sunKey.shadow.bias = -0.0015;
        this.scene.add(sunKey, sunKey.target);

        // 2. Overhead warm dome lamp: SCAD (0.55, -0.25, 2.14) -> Three (0.55, 2.14, 0.25)
        const domeLamp = new THREE.PointLight(0xffcc99, 5.5, 6.5, 1.6);
        domeLamp.position.set(0.55, 2.10, 0.25);
        this.scene.add(domeLamp);

        // 3. Cool dusk rim light through the port door window: SCAD (-1.64, -0.72, 1.35) -> (-1.64, 1.35, 0.72)
        const windowRim = new THREE.SpotLight(0x9ac0ff, 5.2, 5.5, Math.PI * 0.45, 0.65, 1.3);
        windowRim.position.set(-1.52, 1.35, 0.72);
        windowRim.target.position.set(0.0, 0.95, -0.20);
        this.scene.add(windowRim, windowRim.target);

        // 4. Subtle neutral eye catchlight behind camera: SCAD (1.35, -1.62, 1.08) -> (1.35, 1.08, 1.62)
        const catchlight = new THREE.PointLight(0xf2f7ff, 1.15, 5.0, 1.5);
        catchlight.position.set(1.35, 1.08, 1.62);
        this.scene.add(catchlight);
    }

    // Bright overcast daylight pane outside the port sliding-door window (matches Desktop bright window backdrop).
    private buildPortWindowGlow() {
        const pane = new THREE.Mesh(
            new THREE.PlaneGeometry(0.84, 0.76),
            new THREE.MeshBasicMaterial({ color: 0xf4f7fb })
        );
        pane.position.set(-1.66, 1.35, 0.72);
        pane.rotation.y = Math.PI * 0.5;
        this.scene.add(pane);
    }

    private async loadCabinModel(manifest: Manifest) {
        const shared = manifest.shared?.files;
        const cabinFile = shared?.["cabin.glb"];
        if (!cabinFile) return;

        try {
            await MeshoptDecoder.ready;
            const cache = new Assets();
            const bytes = await cache.read(cabinFile);
            const loader = new GLTFLoader().setMeshoptDecoder(MeshoptDecoder);
            const base = assetURL(cabinFile.path.replace(/[^/]+$/, ""));
            const gltf = await loader.parseAsync(bytes, base);
            gltf.scene.traverse(obj => {
                const mesh = obj as THREE.Mesh;
                if (!mesh.isMesh) return;
                mesh.castShadow = true;
                mesh.receiveShadow = true;
            });
            this.cabinGroup.clear();
            this.cabinGroup.add(gltf.scene);
            if (this.active) this.renderOnce();
        } catch (err) {
            console.warn("Lobby cabin.glb load failed:", err);
        }
    }

    private attachPart(object: THREE.Object3D, bone: number, name: string): AttachedPart {
        const clone = object.clone();
        clone.matrixAutoUpdate = false;
        clone.traverse(child => {
            const mesh = child as THREE.Mesh;
            if (!mesh.isMesh) return;
            mesh.castShadow = true;
            mesh.receiveShadow = true;
        });
        this.survivorRoot.add(clone);
        return { bone, name, object: clone };
    }

    private buildSurvivor() {
        // Exact Desktop seated origin on middle jump seat (NextDayzLobby.cpp:208)
        this.survivorRoot.position.set(0.0, 0.0, -0.25);
        for (const part of this.assets.survivor.parts) {
            this.bodyParts.push(this.attachPart(part.object, part.bone, part.name));
        }
        this.scene.add(this.survivorRoot);
        this.applyPose(0);
    }

    // Updates visible clothing when the player changes carried/stored gear.
    setLoadout(itemIds: string[]) {
        // Keep starter field kit visible when the player hasn't picked clothing yet so the cabin looks like Desktop.
        const wornIds = itemIds.some(id =>
            this.assets.clothes.parts.some(p => p.name.startsWith(`bone_${id}__`)))
            ? itemIds
            : [...itemIds, ...DEFAULT_CABIN_WARDROBE];
        const key = [...new Set(wornIds)].sort().join(",");
        if (key === this.gearKey) return;
        this.gearKey = key;

        for (const part of this.gearParts) this.survivorRoot.remove(part.object);
        this.gearParts = [];

        const owned = new Set(wornIds);
        let hasTorsoCoat = false;
        let hasTrousers = false;
        for (const part of this.assets.clothes.parts) {
            const sep = part.name.indexOf("__");
            if (sep < 0) continue;
            const id = part.name.slice(5, sep);
            if (!owned.has(id)) continue;
            const dest = part.name.slice(sep + 2);
            const boneName = "bone_" + (dest === "harness" ? "torso" : dest);
            const boneIndex = this.assets.survivorBones.indexOf(boneName);
            if (boneIndex < 0) continue;
            if (dest === "upperarm_l") hasTorsoCoat = true;
            if (dest === "thigh_l") hasTrousers = true;
            this.gearParts.push(this.attachPart(part.object, boneIndex, part.name));
        }

        for (const part of this.bodyParts) {
            const upper = part.name === "bone_torso" || /bone_(upperarm|forearm)_/.test(part.name);
            const lower = part.name === "bone_pelvis" || /bone_(thigh|calf|foot)_/.test(part.name);
            part.object.visible = !(hasTorsoCoat && upper) && !(hasTrousers && lower);
        }

        this.applyPose(this.elapsed);
    }

    // Evaluates the exact Desktop "cabin_seated" skeletal clip using RigPoseOps.cpp math:
    //   translation = bindT + bindR * (bindS * pose.t)
    //   rotation    = normalize(bindR * pose.r)
    //   scale       = bindS * pose.s
    private applyPose(timeSeconds: number) {
        const bones = this.rig.bones;
        const clip = this.seatedClip;
        const clipTime = clip && clip.duration > 1e-5
            ? (clip.loop ? (timeSeconds % clip.duration) : Math.min(timeSeconds, clip.duration))
            : 0;

        // Build per-bone channel lookup once per frame (fast: <= 20 channels)
        const channelByBone = new Map<number, RigChannel>();
        if (clip) {
            for (const ch of clip.channels) channelByBone.set(ch.bone, ch);
        }

        for (let i = 0; i < bones.length; ++i) {
            const b = bones[i];
            const ch = channelByBone.get(i);

            this.tmpT.set(0, 0, 0);
            this.tmpR.identity();
            this.tmpS.set(1, 1, 1);
            if (ch) {
                if (ch.pos.length) sampleVec3(ch.pos, clipTime, this.tmpT);
                if (ch.rot.length) sampleQuat(ch.rot, clipTime, this.tmpR);
                if (ch.scale.length) sampleVec3(ch.scale, clipTime, this.tmpS);
            }

            // Compose local bone matrix exactly like RigPoseOps.cpp:43-46
            this.tmpPos.copy(this.tmpT).multiply(b.bindS).applyQuaternion(b.bindR).add(b.bindT);
            this.tmpRot.copy(b.bindR).multiply(this.tmpR).normalize();
            this.tmpScale.copy(b.bindS).multiply(this.tmpS);
            this.tmpLocal.compose(this.tmpPos, this.tmpRot, this.tmpScale);

            if (b.parent >= 0 && b.parent < i) {
                this.boneWorlds[i].multiplyMatrices(this.boneWorlds[b.parent], this.tmpLocal);
            } else {
                this.boneWorlds[i].copy(this.tmpLocal);
            }
        }

        for (const part of this.bodyParts) {
            if (part.bone >= 0 && part.bone < this.boneWorlds.length) {
                part.object.matrix.copy(this.boneWorlds[part.bone]);
                part.object.matrixWorldNeedsUpdate = true;
            }
        }
        for (const part of this.gearParts) {
            if (part.bone >= 0 && part.bone < this.boneWorlds.length) {
                part.object.matrix.copy(this.boneWorlds[part.bone]);
                part.object.matrixWorldNeedsUpdate = true;
            }
        }
    }

    setActive(active: boolean) {
        if (this.active === active) return;
        this.active = active;
        if (active) {
            this.resize();
            this.lastTime = performance.now();
            this.loop(this.lastTime);
        } else if (this.rafId) {
            cancelAnimationFrame(this.rafId);
            this.rafId = 0;
        }
    }

    private resize() {
        const w = Math.max(1, this.host.clientWidth);
        const h = Math.max(1, this.host.clientHeight);
        this.camera.aspect = w / h;
        this.camera.updateProjectionMatrix();
        this.renderer.setSize(w, h, false);
    }

    private renderOnce() {
        this.applyPose(this.elapsed);
        const swayX = Math.sin(this.elapsed * 0.45) * 0.015;
        const swayY = Math.cos(this.elapsed * 0.65) * 0.010;
        this.camera.position.set(
            this.baseCamPos.x + this.panOffset * 0.65 + swayX,
            this.baseCamPos.y + swayY,
            this.baseCamPos.z - Math.abs(this.panOffset) * 0.25
        );
        this.camera.lookAt(this.baseCamTarget.x + this.panOffset * 0.35, this.baseCamTarget.y, this.baseCamTarget.z);
        this.renderer.render(this.scene, this.camera);
    }

    private loop = (now: number) => {
        if (!this.active) return;
        const dt = Math.min((now - this.lastTime) / 1000, 0.1);
        this.lastTime = now;
        this.elapsed += dt;
        this.renderOnce();
        this.rafId = requestAnimationFrame(this.loop);
    };

    destroy() {
        this.setActive(false);
        this.resizeObserver.disconnect();
        this.renderer.dispose();
    }
}
