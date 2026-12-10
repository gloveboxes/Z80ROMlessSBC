import { writeFile } from "node:fs/promises";

const output = new URL(
  "../src/stage11_extension_board/test_ATTiny85/speaker-hp9556.svg",
  import.meta.url,
);
const columns = "ABCDEFGHIJKLMNOP";
const rows = Array.from({ length: 20 }, (_, index) => index + 1);
const supplyFingers = ["A", "E", "I", "M", "P"];
const groundFingers = ["D", "H", "L"];
const linkPairs = ["BC", "FG", "JK", "NO"];
const speakerStartRow = 10;
const socket = ["G2", "G3", "G4", "G5", "J5", "J4", "J3", "J2"];
const resistors = [
  ["R1", "A2", "F2"],
  ["R2", "K4", "O4"],
  ["R3", "D3", "B6"],
  ["R4", "J8", "E8"],
  ["R5", "K8", "N9"],
];
const trimpot = ["N8", "O7", "N6"];
const transistor = ["D7", "C7", "C8"];
const diode = ["B9", "E9"];
const capacitors = [
  ["C1", "H6", "I6"],
  ["C2", "D6", "E6"],
  ["C3", "D4", "E4"],
];
const jumpers = [
  ["W1", "F5", "H5", 0, -10],
  ["W2", "I2", "K2", 0, -9],
  ["W3", "O4", "C6", -31, -1],
  ["W4", "N7", "K9", 15, 0],
];
const bridges = [
  ["B1", "B6", "B7"],
  ["B2", "B8", "B9"],
  ["B3", "O6", "O7"],
  ["B4", "O8", "O9"],
];
const leads = [
  ["GND", "L2", 0, -10, "end"],
  ["3.3 V", "M2", 16, -10, "start"],
  ["SCL", "K3", 23, -10, "start"],
  ["SDA", "K5", 23, 10, "start"],
  ["Speaker +", "J9", -11, 0, "end"],
  ["Speaker −", "B8", 10, -12, "start"],
];

function point(hole, underside = false) {
  const column = columns.indexOf(hole[0]);
  return [72 + 22 * (underside ? 15 - column : column), 182 + 22 * (Number(hole.slice(1)) - 1)];
}

function line([x1, y1], [x2, y2], style) {
  return `<line x1="${x1}" y1="${y1}" x2="${x2}" y2="${y2}" class="${style}"/>`;
}

function circle([x, y], radius, style) {
  return `<circle cx="${x}" cy="${y}" r="${radius}" class="${style}"/>`;
}

function label(x, y, value, style = "label", anchor = "middle") {
  return `<text x="${x}" y="${y}" class="${style}" text-anchor="${anchor}">${value}</text>`;
}

function board(underside) {
  const pads = rows.flatMap((row) => [...columns].map((column) => {
    const hole = column + row;
    const position = point(hole, underside);
    if (!underside) return circle(position, 2.8, "plain-hole");
    let net = "pair";
    if (row === 1 || "AP".includes(column) || (row < 20 && supplyFingers.includes(column))) {
      net = "supply";
    } else if (row === 20 || groundFingers.includes(column)) {
      net = "ground";
    }
    return `<g data-hole="${hole}">${circle(position, 6.4, net)}${circle(position, 2.8, "drill")}</g>`;
  }));
  const copper = [
    ["A1", "P1", "supply"],
    ...supplyFingers.map((column) => [column + 1, column + ("AP".includes(column) ? 20 : 19), "supply"]),
    ["B20", "O20", "ground"],
    ...groundFingers.map((column) => [column + 2, column + 20, "ground"]),
    ...rows.slice(1, -1).flatMap((row) => linkPairs.map(([left, right]) => [left + row, right + row, "pair"])),
  ];
  const speakerAreaTop = point("A" + speakerStartRow)[1] - 11;
  return `
    <rect x="36" y="100" width="402" height="572" rx="4" class="board"/>
    ${underside ? "" : `<rect x="64" y="${speakerAreaTop}" width="347" height="${614 - speakerAreaTop}" rx="6" class="speaker-area"/>`}
    ${[[81, 123], [393, 123], [81, 645], [393, 645]].map((p) => circle(p, 15, "mount")).join("\n    ")}
    ${label(237, 129, "101S-UCC end", "edge")}
    ${underside ? label(237, 146, "I is +3.3 V · H is GND") : ""}
    ${label(237, 656, "Snap edge", "edge")}
    <path d="M 36 670 H 438" class="snap"/>
    ${[...columns].map((column) => label(point(column + 1, underside)[0], 162, column, "axis")).join("\n    ")}
    ${rows.map((row) => label(51, point("A" + row)[1] + 4, row, "axis")).join("\n    ")}
    ${underside ? copper.map(([a, b, net]) =>
      `<g data-copper="${a} ${b}">${line(point(a, true), point(b, true), "track " + net)}</g>`).join("\n    ") : ""}
    ${pads.join("\n    ")}`;
}

function component(name, holes, drawing) {
  return `<g id="${name}" data-pads="${holes.join(" ")}">${drawing}</g>`;
}

function axial(name, holes, banded = false) {
  const [start, end] = holes.map((hole) => point(hole));
  const x = (start[0] + end[0]) / 2;
  const y = (start[1] + end[1]) / 2;
  const width = banded ? 37 : 48;
  const angle = Math.atan2(end[1] - start[1], end[0] - start[0]) * 180 / Math.PI;
  return component(name, holes, `
    ${line(start, end, "lead")}
    <g transform="rotate(${angle} ${x} ${y})">
      <rect x="${x - width / 2}" y="${y - 8}" width="${width}" height="16" rx="5" class="${banded ? "diode" : "resistor"}"/>
      ${banded ? line([x + 12, y - 7], [x + 12, y + 7], "band") : ""}
    </g>
    ${label(x - (banded ? 3 : 0), y + 4, name, banded ? "part-light" : "part-dark")}
    ${[start, end].map((p) => circle(p, 3.4, "pin")).join("")}`);
}

function componentSide() {
  const [x, y] = point(socket[0]);
  const body = `
    <path d="M ${x - 8} ${y - 10} h 33 a 8 8 0 0 0 16 0 h 33 v 86 h -82 Z" class="chip"/>
    ${label(x + 33, y + 37, "U1", "part-light")}
    ${socket.map((hole, index) => {
      const [pinX, pinY] = point(hole);
      return circle([pinX, pinY], 3.6, "socket-pin")
        + label(pinX + (index < 4 ? 12 : -12), pinY + 4, index + 1, "part-light");
    }).join("")}`;
  const caps = capacitors.map(([name, left, right]) => {
    const [start, end] = [point(left), point(right)];
    const [x, y] = [(start[0] + end[0]) / 2, start[1]];
    if (name === "C3") {
      // Offset the radial body away from R3's diagonal.
      const center = [x + 9, y + 9];
      return component(name, [left, right], `
        ${line(start, center, "lead")}${line(end, center, "lead")}
        <rect x="${center[0] - 14}" y="${center[1] - 9}" width="28" height="18" rx="8" class="chip"/>
        ${label(center[0] + 5, center[1] + 4, "+", "part-light")}
        ${label(center[0] + 19, center[1] + 4, name, "label", "start")}`);
    }
    return component(name, [left, right], `
      ${line(start, end, "lead")}
      <rect x="${x - 8}" y="${y - 6}" width="16" height="12" rx="3" class="ceramic"/>
      ${label(x + 24, y + 15, name, "label", "start")}`);
  });
  const transistorPins = transistor.map((hole, index) => {
    const [x, y] = point(hole);
    const offsets = [[13, 4], [-1, -8], [14, 4]];
    return circle([x, y], 5, "q-pin")
      + label(x + offsets[index][0], y + offsets[index][1], "EBC"[index], "part-dark");
  }).join("");
  const external = leads.map(([name, hole, dx, dy, anchor]) => {
    const [x, y] = point(hole);
    return `<g data-pads="${hole}">${line([x, y], [x + dx, y + dy], "callout")}
      ${circle([x, y], 4.2, "wire-pad")}${label(x + dx + (dx > 0 ? 4 : -4), y + dy + 4, name, "external", anchor)}</g>`;
  });
  const [emitterX, emitterY] = point(transistor[0]);
  const [wiperX, wiperY] = point(trimpot[1]);
  const adjusterX = wiperX - 12;
  return [
    component("U1", socket, body),
    ...resistors.map(([name, ...holes]) => axial(name, holes)),
    axial("D1", diode, true),
    ...caps,
    component("Q1", transistor, transistorPins + label(emitterX + 69, emitterY + 12, "Q1", "label", "start")),
    component("RV1", trimpot, `
      <rect x="${wiperX - 29}" y="${wiperY - 28}" width="56" height="56" rx="5" class="trimpot"/>
      ${circle([adjusterX, wiperY], 9, "adjuster")}
      <path d="M ${adjusterX - 5} ${wiperY} h 10 m -5 -5 v 10" class="lead"/>
      ${label(wiperX, wiperY - 34, "RV1")}
      ${trimpot.map((hole) => circle(point(hole), 3.4, "pin")).join("")}
      `),
    ...external,
    label(237, point("A15")[1] + 15, `Speaker area · rows ${speakerStartRow}–20`, "speaker-label"),
  ].join("\n    ");
}

function solderSide() {
  return [...jumpers, ...bridges].map(([name, a, b, dx = 15, dy = 4]) => {
    const start = point(a, true);
    const end = point(b, true);
    const isBridge = name.startsWith("B");
    const style = isBridge ? "bridge" : "jumper";
    const wire = (classes) => {
      if (name !== "W3") return line(start, end, classes);
      // Run between rows 5 and 6 to leave W1's solder joints visible.
      return `<path d="M ${start.join(" ")} L ${start[0] + 44} ${end[1] - 11} H ${end[0] - 57} L ${end.join(" ")}" class="${classes}" fill="none"/>`;
    };
    return component(name, [a, b], `
      ${wire("wire-outline " + style)}${wire(style)}
      ${circle(start, 3.3, name === "W3" ? "solder-joint" : "pin")}${circle(end, 3.3, "pin")}
      ${label((start[0] + end[0]) / 2 + dx, (start[1] + end[1]) / 2 + dy, name, "wire-label")}`);
  }).join("\n    ");
}

const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="960" height="735" viewBox="0 0 960 735" role="img" aria-labelledby="title description">
  <!-- Generated with node scripts/build-stage11-speaker-layout.mjs -->
  <title id="title">ATtiny85 speaker circuit on half a Jaycar HP9556</title>
  <desc id="description">Top component layout with a speaker level trimpot and rows ${speakerStartRow}–20 reserved for a speaker. The copper underside is mirrored left-to-right and shows the factory copper, insulated jumpers and tinned-wire bridges. W3 attaches to the solder joint of R2 at O4.</desc>
  <style>
    text { font-family: system-ui, sans-serif; fill: #202c34; }
    .title { font-size: 23px; font-weight: 700; }
    .heading { font-size: 17px; font-weight: 700; }
    .sub, .edge, .axis, .label, .external, .wire-label { font-size: 12px; }
    .sub, .edge, .axis { fill: #45535a; }
    .axis, .label, .external, .wire-label { font-weight: 650; }
    .board { fill: #f5e2bb; stroke: #877355; }
    .speaker-area { fill: #f6ecd0; stroke: #8b795a; stroke-dasharray: 5 4; }
    .speaker-label { fill: #54452f; font-size: 13px; font-weight: 650; }
    .snap { stroke: #877355; stroke-dasharray: 5 4; }
    .mount { fill: #fff; stroke: #ad9470; }
    .plain-hole { fill: #9a8060; }
    .drill { fill: #fff5db; }
    .supply { fill: #bd4c3c; }
    .ground { fill: #39758d; }
    .pair { fill: #af7b50; }
    .track { stroke-width: 6; stroke-linecap: round; }
    .track.supply { stroke: #bd4c3c; }
    .track.ground { stroke: #39758d; }
    .track.pair { stroke: #af7b50; }
    .chip, .diode, .q-pin { fill: #25313b; }
    .resistor { fill: #fcf3df; stroke: #8b6c48; }
    .ceramic { fill: #a75422; stroke: #713713; }
    .trimpot { fill: #275583; stroke: #203d56; }
    .adjuster { fill: #faf5eb; stroke: #203d56; }
    .pin, .socket-pin { fill: #faf5eb; stroke: #25313b; stroke-width: 1.5; }
    .socket-pin { stroke: #d8e4e8; stroke-width: 1; }
    .lead, .band { stroke: #33434a; stroke-width: 2; }
    .band { stroke: #f5dfae; stroke-width: 4; }
    .part-light, .part-dark { font-size: 11px; font-weight: 650; }
    .part-light { fill: #fff; }
    .callout { stroke: #29594c; stroke-width: 1.5; }
    .wire-pad { fill: #eafaf2; stroke: #29594c; stroke-width: 2; }
    .external { fill: #215345; }
    .jumper, .bridge { stroke-width: 3.5; stroke-linecap: round; }
    .jumper { stroke: #60468e; stroke-dasharray: 5 3; }
    .bridge { stroke: #25313b; }
    .wire-outline { stroke: #fff5db; stroke-width: 7; stroke-dasharray: none; }
    .solder-joint { fill: #60468e; stroke: #25313b; stroke-width: 1.5; }
    .wire-label { paint-order: stroke; stroke: #f5e2bb; stroke-width: 3; stroke-linejoin: round; }
    .legend { font-size: 13px; }
  </style>
  <rect width="960" height="735" fill="#fff"/>
  ${label(480, 32, "ATtiny85 speaker · HP9556 half-board", "title")}
  <g id="component-side" transform="translate(7)">
    ${label(237, 68, "Component side", "heading")}
    ${label(237, 87, "Insert parts from this side", "sub")}
    ${board(false)}
    ${componentSide()}
  </g>
  <g id="copper-side" transform="translate(479)">
    ${label(237, 68, "Copper underside", "heading")}
    ${label(237, 87, "Flip left to right · row 1 stays at the top", "sub")}
    ${board(true)}
    ${solderSide()}
  </g>
  ${circle([68, 704], 4.2, "wire-pad")}${label(80, 709, "Wire connection", "legend", "start")}
  ${line([221, 704], [244, 704], "track supply")}${label(254, 709, "3.3 V copper", "legend", "start")}
  ${line([359, 704], [382, 704], "track ground")}${label(392, 709, "GND copper", "legend", "start")}
  ${line([493, 704], [516, 704], "track pair")}${label(526, 709, "Copper pair", "legend", "start")}
  ${line([625, 704], [648, 704], "jumper")}${label(658, 709, "Insulated jumper", "legend", "start")}
  ${line([791, 704], [814, 704], "bridge")}${label(824, 709, "Tinned-wire bridge", "legend", "start")}
</svg>
`;

await writeFile(output, svg.replace(/[ \t]+$/gm, ""));
