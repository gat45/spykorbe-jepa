from continu import *
def gen(seed):
    for mode in ['temoin','fin','local','sanslatent']:entrainer(seed,mode)
    for mode in ['continu','fixe','lisse','fr','muet']:train2(seed,mode)
if __name__=='__main__':
    for s in sys.argv[1:]:gen(int(s))
