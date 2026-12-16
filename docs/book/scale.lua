-- О13 mkbook: every picture at one scale, its pixels as on the machine's screen: 800 px = 128 mm (0.16 mm a pixel);
-- the PNG's width from its header (IHDR: bytes 17-20, big-endian)
local function png_width(path)
  local f = io.open(path, 'rb')
  if not f then return nil end
  local h = f:read(24)
  f:close()
  if not h or #h < 24 or h:sub(2, 4) ~= 'PNG' then return nil end
  local a, b, c, d = h:byte(17, 20)
  return ((a * 256 + b) * 256 + c) * 256 + d
end
function Image(img)
  if img.attributes.width then return img end
  local w = png_width(img.src)
  if w then img.attributes.width = string.format('%.1fmm', w * 0.16) end
  return img
end
