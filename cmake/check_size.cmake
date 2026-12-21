# Falha o build se o executável passar do limite (SDD RNF-02).
file(SIZE "${EXE}" sz)
math(EXPR kb "${sz} / 1024")
message(STATUS "gantt.exe: ${sz} bytes (${kb} KB), limite ${MAX} bytes")
if(sz GREATER MAX)
  message(FATAL_ERROR "gantt.exe tem ${sz} bytes, acima do limite de ${MAX} bytes")
endif()
