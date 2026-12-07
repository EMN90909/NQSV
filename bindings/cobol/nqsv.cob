       IDENTIFICATION DIVISION.
       PROGRAM-ID. NQSVTEST.
       DATA DIVISION.
       WORKING-STORAGE SECTION.
       01 RES PIC S9(9) COMP-5.
       PROCEDURE DIVISION.
           CALL "nqsv_abi_version" RETURNING RES.
           IF RES NOT = 2
               STOP RUN RETURNING 1
           END-IF.
           DISPLAY "COBOL_NQSV_OK".
           STOP RUN.
