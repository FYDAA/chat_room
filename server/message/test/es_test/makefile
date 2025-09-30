# 消息ES测试编译配置
main : main.cc
	c++ $^ -o $@ \
		-I../../../odb/ \
		-I../../../common/ \
		-I./ \
		-std=c++17 \
		-lfmt -lspdlog -lgflags -lcpr -lelasticlient \
		-lboost_system -lboost_date_time \
		/usr/lib/x86_64-linux-gnu/libjsoncpp.so.19