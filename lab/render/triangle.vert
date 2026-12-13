#version 450
// SPDX-License-Identifier: MIT
void main() {
  vec2 p = (gl_VertexIndex == 0) ? vec2(-0.75, -0.75)
         : (gl_VertexIndex == 1) ? vec2(0.75, -0.75) : vec2(0.0, 0.75);
  gl_Position = vec4(p, 0.0, 1.0);
}
