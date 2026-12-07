module Main where
validateNqsv :: String -> Bool
validateNqsv s = let cs = map (length . words) (lines s) in not (null cs) && all (== head cs) cs
main :: IO ()
main = if validateNqsv "id name score\n1 alice 95\n2 bob 88\n" then putStrLn "HASKELL_NQSV_OK" else fail "err"
