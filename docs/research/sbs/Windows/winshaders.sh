set -eu
for pair in 'fs.vert fsVertSpv' 'efx_prof.frag efxProfFragSpv'; do
  set -- $pair
  glslangValidator -V "wintree/shaders/$1" -o "winobj/$1.spv"
  spirv-val --target-env vulkan1.3 "winobj/$1.spv"
  file="${1/./_}"
  cmake -DSRC="$PWD/winobj/$1.spv" -DNAME="$2" -DDST="$PWD/winobj/${file}_sp.h" -P wintree/cmake/embed.cmake
done
