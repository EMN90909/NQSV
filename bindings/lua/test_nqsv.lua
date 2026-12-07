local s = "id name score\n1 alice 95\n2 bob 88\n"
local cols = nil
for line in s:gmatch("[^\n]+") do
  local c = 0
  for _ in line:gmatch("%S+") do c = c + 1 end
  if cols == nil then cols = c elseif c ~= cols then os.exit(1) end
end
print("LUA_NQSV_OK")
