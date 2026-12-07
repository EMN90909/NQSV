-module(nqsv).
-export([main/0]).
main() ->
    Lines = string:tokens("id name score\n1 alice 95\n2 bob 88", "\n"),
    Counts = [length(string:tokens(L, " ")) || L <- Lines],
    case lists:usort(Counts) of
        [3] -> io:format("ERLANG_NQSV_OK~n"), halt(0);
        _ -> halt(1)
    end.
