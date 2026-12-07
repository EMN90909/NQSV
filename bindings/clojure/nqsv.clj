(require '[clojure.string :as str])
(let [cs (map #(count (str/split (str/trim %) #" +")) (str/split-lines "id name score\n1 alice 95\n2 bob 88"))]
  (assert (= 1 (count (distinct cs))))
  (println "CLOJURE_NQSV_OK"))
