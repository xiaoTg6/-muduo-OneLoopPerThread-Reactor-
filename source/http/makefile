cc=g++
LIBS = -lpthread
mytest:main.cc
	$(cc) -o $@ $^ $(LIBS)
.PHONY:clean
clean:
	rm -f mytest