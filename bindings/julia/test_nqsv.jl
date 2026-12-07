const LIB = joinpath(@__DIR__, "..", "c", "libnqsv.so")
s = "id name score\n1 alice 95\n2 bob 88\n"
r = Ref{Csize_t}(0); c = Ref{Csize_t}(0)
rc = ccall((:nqsv_validate, LIB), Cint, (Ptr{UInt8}, Csize_t, Ref{Csize_t}, Ref{Csize_t}), s, sizeof(s), r, c)
@assert rc == 0 && r[] == 3 && c[] == 3
println("JULIA_NQSV_OK")
