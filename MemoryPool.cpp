#include <stdio.h>
#include <iostream>
#include <string>
#include <vector>
#include <cassert>
#include <cstddef>

//
//页 [大块内存1] -> 切分 ->[小块1][小块2]....[小块n]
//                   ↑       ↑
//                 allocate  deallocate
//[大块内存2] -> 切分 ->[小块1][小块2]....[小块n]

static inline std::size_t align_up(std::size_t n, std::size_t align) {
	return (n + (align - 1)) & ~(align - 1);
}//内存的向上对齐

class FixedSizePool 
{
public:
	//构造函数：初始化内存池
	explicit FixedSizePool(std::size_t block_size,//每个块的大小
							std::size_t blocks_per_page = 1024) { //每页包含的块的块数，默认是1024块
		blocks_per_page_ = blocks_per_page;//设置每页块数
		block_size_ = adjust_block_size (block_size);//一定要大于等于指针大小，不然连一个指针都无法储存
		free_list_ = nullptr;	//初始化空闲链表为空
	}
	//析构函数：释放所有页内存
	~FixedSizePool() {
		for (void* p : pages_) {//遍历所有页指针，释放内存
			::operator delete[](p);//释放页内存
		}
	}

	//分配一小块内存->将头节点放出去
	void* allocate() {
		if (!free_list_) {//如果空闲链表为空，则扩展内存池
			expand();//扩展内存，分配新的页
		}
		Node* head = free_list_;//获取空闲链表头节点
		free_list_ = head->next;//将链表头指向下一个节点

		return head;//返回分配的内存块
	}

	//归还小块内存->将节点插入到链表头部
	void deallocate(void* p) {
		if (!p) return;//空指针检查
		Node* node = static_cast<Node*>(p);//将void指针转换为Node指针
		node->next = free_list_;//将当前节点指向原空闲链表头
		free_list_ = node;//更新空闲链表头为当前节点

	}

	std::size_t block_size() const { return block_size_; };//获取每块大小
	std::size_t blocks_per_page() const { return blocks_per_page_; };//获取每页块数

private:
	std::size_t adjust_block_size(std::size_t s) {
		std::size_t min = sizeof(void*);//每块内存最小大小为指针的大小（4/8字节）
		std::size_t a = align_up(s < min ? min : s,alignof(void*));//向上对齐
		return a;
	}

	//每次向系统申请一页内存，并把这一页内存切为很多小块，并把这些小块挂到空闲链表中
	void expand() {
		//一整页内存的字节数
		std::size_t page_bytes = block_size_ * blocks_per_page_;//计算每一页内存的总字节数（每块的大小*每一页块的数量）
		char* page = static_cast<char*>(::operator new[](page_bytes));//向系统申请一页内存
		pages_.push_back(page);//将新分配的页内存地址保存到pages_中，方便析构时释放

		//将一整页拆分成blocks_per_page_块小内存，串成链表free_list_
		for (std::size_t i = 0 ; i < blocks_per_page_; i++) {
			char* addr = page + i * block_size_;//计算每个小块的地址
			Node* n = reinterpret_cast<Node*>(addr);//将地址转换为Node指针
			n->next = free_list_;//新节点指向原链表头
			free_list_ = n;	//更新链表头为新节点
		}
	}

	//链表节点结构体，用于管理空闲内存块
	struct Node{ Node * next; };//指针大小4/8字节
	//成员变量
	std::size_t block_size_;//每个内存块的大小
	std::size_t blocks_per_page_;//每页包含的内存块数量
	Node* free_list_;//空闲小块单向链表头
	std::vector<void*> pages_;//所有已经分配的“页”-析构的时候可以统一释放
};



///////////应用


struct Particle {
	float x, y, z;//位置坐标
	int life;//生命周期

	static void* operator new(std::size_t n);//重载new，用于内存池分配
	static void operator delete(void* p) noexcept;//重载delete，用于内存池释放
	void update() { ++life; }
};

static FixedSizePool g_garticle_pool(sizeof(Particle), 4096);//Particle内存池实例

//Particle的new功能实现--从内存池分配
void* Particle::operator new(std::size_t n) {
	return g_garticle_pool.allocate();
}

//Particle的delete功能实现--归还内存池
void Particle::operator delete(void* p) noexcept {
	g_garticle_pool.deallocate(p);
}

//主函数:内存池测试
int main() {
	std::vector<Particle*> vec;//存储Particle指针的容器
	vec.reserve(10000);//预留空间，避免频繁扩容

	//创建10000个Particle对象
	for (int i = 0; i < 10000; i++) {
		Particle* p = new Particle{ 0,0,0,0 };//使用重载new创建Particle对象
		vec.push_back(p);//添加到容器中
	}

	/////子弹更新等业务

	for (auto* p : vec) delete p;//使用重载delete释放Particle对象
	//输出内存池信息
	std::cout<<"BlockSize = "<< g_garticle_pool.block_size()
			 <<", BlocksPerPage = "<<g_garticle_pool.blocks_per_page()
		     << std::endl;
	return 0;
}