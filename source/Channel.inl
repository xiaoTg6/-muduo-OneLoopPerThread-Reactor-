inline void Channel::Remove()
{
    return _loop->RemoveEvent(this);
}

inline void Channel::Update()
{
    return _loop->UpdataEvent(this);
}